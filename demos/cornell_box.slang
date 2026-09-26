// Cornell Box Path Tracer (Slang)
// Fixed version:
//   * non-repeating per-frame/per-sample RNG seed
//   * 24-bit float RNG conversion that never rounds to 1.0
//   * RGBA32_FLOAT linear progressive accumulation
//   * configurable samples-per-pixel per frame
//   * NEE for the rectangular ceiling light
//   * Russian roulette after throughput update

static const float PI = 3.14159265358979323846;
static const int MAX_BOUNCES = 5;
static const float RAY_EPSILON = 0.0015;
static const float FIREFLY_CLAMP = 30.0;
static const float EXPOSURE = 1.0;
static const float3 LIGHT_EMISSION = float3(17.0, 12.0, 4.0);

struct CameraParams
{
    float4x4 invView;
    float4x4 invProj;
    uint width;
    uint height;
    uint frameIndex;
    uint samplesPerPixel;
};

struct Vertex
{
    // Keep the GPU struct layout identical on Vulkan and D3D12.
    // C++ Vertex is two 16-byte slots: position at offset 0, normal at offset 16.
    float4 position;
    float4 normal;
};

[[vk::binding(0, 0)]] RaytracingAccelerationStructure scene : register(t0, space0);
[[vk::binding(1, 0)]] RWTexture2D<float4> outputImage : register(u1, space0);
[[vk::binding(2, 0)]] ConstantBuffer<CameraParams> camera : register(b2, space0);
[[vk::binding(3, 0)]] StructuredBuffer<Vertex> vertices : register(t3, space0);
[[vk::binding(4, 0)]] StructuredBuffer<uint> indices : register(t4, space0);
[[vk::binding(5, 0)]] StructuredBuffer<float> colorData : register(t5, space0);
[[vk::binding(6, 0)]] RWTexture2D<float4> accumulationImage : register(u6, space0);

struct RayPayload
{
    float3 albedo;
    float hitT;
    float3 normal;
    uint materialFlags;
};

// -----------------------------------------------------------------------------
// RNG
// -----------------------------------------------------------------------------

uint pcgHash(uint v)
{
    uint state = v * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

struct RNG
{
    uint state;
};

RNG createRNG(uint2 pixel, uint frame, uint sampleIndex)
{
    // Hash each dimension separately instead of putting the frame into high bits.
    // The old frame * 2^28 seed repeated every 16 frames in 32-bit arithmetic.
    uint s = pcgHash(pixel.x + 0xA511E9B3u);
    s = pcgHash(s ^ pcgHash(pixel.y + 0x63D83595u));
    s = pcgHash(s ^ pcgHash(frame + 0x9E3779B9u));
    s = pcgHash(s ^ pcgHash(sampleIndex + 0xB5297A4Du));

    RNG rng;
    rng.state = s;
    return rng;
}

float nextFloat(inout RNG rng)
{
    rng.state = pcgHash(rng.state);

    // A float has 24 bits of integer precision.  Taking the upper 24 bits avoids
    // uint->float rounding producing exactly 1.0 for very large uint values.
    return float(rng.state >> 8u) * (1.0 / 16777216.0);
}

// -----------------------------------------------------------------------------
// Sampling
// -----------------------------------------------------------------------------

float3 sampleCosineHemisphere(float3 n, inout RNG rng)
{
    float u1 = nextFloat(rng);
    float u2 = nextFloat(rng);

    float r = sqrt(u1);
    float theta = 2.0 * PI * u2;
    float x = r * cos(theta);
    float y = r * sin(theta);
    float z = sqrt(max(0.0, 1.0 - u1));

    float3 up = abs(n.y) < 0.999
        ? float3(0.0, 1.0, 0.0)
        : float3(1.0, 0.0, 0.0);

    float3 t = normalize(cross(up, n));
    float3 b = cross(n, t);

    return normalize(t * x + b * y + n * z);
}

float3 sampleAreaLight(inout RNG rng, out float3 lightNormal, out float lightArea)
{
    float u = nextFloat(rng);
    float v = nextFloat(rng);

    // Same rectangle as the last quad in BuildCornellBoxGeometry().
    float3 p0 = float3(3.43, 5.486, 2.27);
    float3 edgeU = float3(0.0, 0.0, 3.32 - 2.27);
    float3 edgeV = float3(2.13 - 3.43, 0.0, 0.0);

    lightNormal = float3(0.0, -1.0, 0.0);
    lightArea = length(cross(edgeU, edgeV));

    return p0 + edgeU * u + edgeV * v;
}

// -----------------------------------------------------------------------------
// Geometry helpers
// -----------------------------------------------------------------------------

float3 GetTriangleNormal(uint triIdx, float2 bary)
{
    uint i0 = indices[triIdx * 3 + 0];
    uint i1 = indices[triIdx * 3 + 1];
    uint i2 = indices[triIdx * 3 + 2];

    float3 n0 = vertices[i0].normal.xyz;
    float3 n1 = vertices[i1].normal.xyz;
    float3 n2 = vertices[i2].normal.xyz;

    return normalize(
        n0 * (1.0 - bary.x - bary.y) +
        n1 * bary.x +
        n2 * bary.y);
}

float3 GetTriangleColor(uint triIdx)
{
    // Geometry is emitted one quad at a time, two triangles per quad and
    // 4 vertices * 3 floats = 12 color floats per quad.
    uint quadIdx = triIdx / 2;
    uint base = quadIdx * 12;
    return float3(colorData[base], colorData[base + 1], colorData[base + 2]);
}

bool IsLightTriangle(uint triIdx)
{
    // 5 room walls + 5 tall-box faces + 5 short-box faces + 1 light
    // = 16 quads = 32 triangles.  Light is the final quad: triangles 30,31.
    return triIdx >= 30;
}

float maxComponent(float3 v)
{
    return max(v.x, max(v.y, v.z));
}

float3 clampLuminance(float3 c, float maxLum)
{
    float lum = dot(c, float3(0.2126, 0.7152, 0.0722));
    if (lum > maxLum)
        c *= maxLum / lum;
    return c;
}

// -----------------------------------------------------------------------------
// Hit / miss shaders
// -----------------------------------------------------------------------------

[shader("closesthit")]
void ClosestHit(inout RayPayload payload, BuiltInTriangleIntersectionAttributes attribs)
{
    uint triIdx = PrimitiveIndex();
    float2 bary = attribs.barycentrics;

    payload.hitT = RayTCurrent();
    payload.normal = GetTriangleNormal(triIdx, bary);
    payload.albedo = GetTriangleColor(triIdx);
    payload.materialFlags = IsLightTriangle(triIdx) ? 1u : 0u;
}

[shader("miss")]
void Miss(inout RayPayload payload)
{
    payload.albedo = float3(0.0, 0.0, 0.0);
    payload.hitT = -1.0;
    payload.normal = float3(0.0, 0.0, 0.0);
    payload.materialFlags = 0u;
}

// -----------------------------------------------------------------------------
// Path tracer
// -----------------------------------------------------------------------------

float3 tracePath(float3 origin, float3 direction, inout RNG rng)
{
    float3 throughput = float3(1.0, 1.0, 1.0);
    float3 radiance = float3(0.0, 0.0, 0.0);

    RayDesc ray;
    ray.Origin = origin;
    ray.Direction = direction;
    ray.TMin = RAY_EPSILON;
    ray.TMax = 10000.0;

    [loop]
    for (int bounce = 0; bounce < MAX_BOUNCES; ++bounce)
    {
        RayPayload payload;
        payload.albedo = float3(0.0, 0.0, 0.0);
        payload.hitT = -1.0;
        payload.normal = float3(0.0, 0.0, 0.0);
        payload.materialFlags = 0u;

        TraceRay(
            scene,
            RAY_FLAG_FORCE_OPAQUE,
            0xFF,
            0,
            0,
            0,
            ray,
            payload);

        if (payload.hitT < 0.0)
            break;

        float3 hitPos = ray.Origin + ray.Direction * payload.hitT;
        float3 hitNormal = normalize(payload.normal);
        float3 albedo = payload.albedo;

        // Always orient the shading normal against the incoming ray.
        if (dot(hitNormal, ray.Direction) > 0.0)
            hitNormal = -hitNormal;

        // We use NEE as the sole direct-light estimator after diffuse bounces,
        // so an emissive hit is only accumulated for a camera ray here.
        if ((payload.materialFlags & 1u) != 0u)
        {
            if (bounce == 0)
                radiance += throughput * LIGHT_EMISSION;
            break;
        }

        // -----------------------------------------------------------------
        // Next-event estimation: one uniform sample on the ceiling rectangle.
        // -----------------------------------------------------------------
        float3 lightNormal;
        float lightArea;
        float3 lightPos = sampleAreaLight(rng, lightNormal, lightArea);

        float3 toLight = lightPos - hitPos;
        float lightDist2 = dot(toLight, toLight);
        float lightDist = sqrt(lightDist2);

        if (lightDist > 2.0 * RAY_EPSILON)
        {
            float3 lightDir = toLight / lightDist;
            float nDotL = dot(hitNormal, lightDir);
            float lightCos = dot(lightNormal, -lightDir);

            if (nDotL > 0.0 && lightCos > 0.0)
            {
                RayDesc shadowRay;
                shadowRay.Origin = hitPos + hitNormal * RAY_EPSILON;
                shadowRay.Direction = lightDir;
                shadowRay.TMin = RAY_EPSILON;
                shadowRay.TMax = max(RAY_EPSILON, lightDist - 2.0 * RAY_EPSILON);

                RayPayload shadowPayload;
                shadowPayload.albedo = float3(0.0, 0.0, 0.0);
                shadowPayload.hitT = 1.0; // stays positive when any opaque hit is accepted
                shadowPayload.normal = float3(0.0, 0.0, 0.0);
                shadowPayload.materialFlags = 0u;

                TraceRay(
                    scene,
                    RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH |
                    RAY_FLAG_SKIP_CLOSEST_HIT_SHADER |
                    RAY_FLAG_FORCE_OPAQUE,
                    0xFF,
                    0,
                    0,
                    0,
                    shadowRay,
                    shadowPayload);

                // A miss shader call sets hitT to -1, so the light is visible.
                if (shadowPayload.hitT < 0.0)
                {
                    // Uniform area PDF = 1 / lightArea.
                    // Geometry conversion: dA -> dOmega = lightCos / r^2.
                    float geometryOverPdf = lightArea * lightCos / lightDist2;
                    float3 brdf = albedo / PI;

                    radiance +=
                        throughput * brdf * LIGHT_EMISSION *
                        nDotL * geometryOverPdf;
                }
            }
        }

        // Cosine-weighted Lambertian continuation.
        // f * cos(theta) / pdf = albedo for pdf = cos(theta)/PI.
        float3 bounceDir = sampleCosineHemisphere(hitNormal, rng);
        throughput *= albedo;

        // Russian roulette after a few surface interactions.  Perform it after
        // throughput has been updated so the continuation probability reflects
        // the energy of the path that will actually continue.
        if (bounce >= 2)
        {
            float continueProbability = clamp(maxComponent(throughput), 0.05, 0.95);
            if (nextFloat(rng) > continueProbability)
                break;
            throughput /= continueProbability;
        }

        ray.Origin = hitPos + hitNormal * RAY_EPSILON;
        ray.Direction = bounceDir;
        ray.TMin = RAY_EPSILON;
        ray.TMax = 10000.0;
    }

    return radiance;
}

// -----------------------------------------------------------------------------
// Ray generation + progressive accumulation
// -----------------------------------------------------------------------------

[shader("raygeneration")]
void RayGen()
{
    uint2 launchIdx = DispatchRaysIndex().xy;
    uint2 launchDim = DispatchRaysDimensions().xy;

    float3 cameraOrigin = mul(float4(0.0, 0.0, 0.0, 1.0), camera.invView).xyz;

    uint spp = max(camera.samplesPerPixel, 1u);
    float3 frameRadiance = float3(0.0, 0.0, 0.0);

    [loop]
    for (uint sampleIndex = 0u; sampleIndex < spp; ++sampleIndex)
    {
        RNG rng = createRNG(launchIdx, camera.frameIndex, sampleIndex);

        // Sub-pixel jitter for AA and independent primary-ray samples.
        float2 jitter = float2(nextFloat(rng), nextFloat(rng));
        float2 uv = (float2(launchIdx) + jitter) / float2(launchDim);
        float2 ndc = uv * 2.0 - 1.0;

        // Match the front-facing Cornell view used by the original demo.
        ndc.x = -ndc.x;
        ndc.y = -ndc.y;

        float4 clipPos = float4(ndc, 0.0, 1.0);
        float4 viewPos = mul(clipPos, camera.invProj);
        viewPos /= viewPos.w;

        float4 worldDir4 = mul(float4(viewPos.xyz, 0.0), camera.invView);
        float3 worldDir = normalize(worldDir4.xyz);

        float3 sampleRadiance = tracePath(cameraOrigin, worldDir, rng);
        sampleRadiance = clampLuminance(sampleRadiance, FIREFLY_CLAMP);
        frameRadiance += sampleRadiance;
    }

    frameRadiance /= float(spp);

    // Keep the entire progressive average in linear HDR float storage.
    // frameIndex == 0 also acts as the accumulation reset after camera motion.
    float3 accumulated;
    if (camera.frameIndex == 0u)
    {
        accumulated = frameRadiance;
    }
    else
    {
        float3 previous = accumulationImage[launchIdx].xyz;
        float weight = 1.0 / float(camera.frameIndex + 1u);
        accumulated = previous + (frameRadiance - previous) * weight;
    }

    accumulationImage[launchIdx] = float4(accumulated, 1.0);

    // Display transform only.  Never feed this 8-bit/tone-mapped value back
    // into the progressive average.
    float3 mapped = float3(1.0, 1.0, 1.0) - exp(-accumulated * EXPOSURE);
    float3 gammaCorrected = pow(max(mapped, float3(0.0, 0.0, 0.0)), 1.0 / 2.2);

    outputImage[launchIdx] = float4(gammaCorrected, 1.0);
}
