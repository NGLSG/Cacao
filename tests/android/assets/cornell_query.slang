// Cornell Box path tracing through Vulkan ray queries. No RT pipeline or SBT.
static const float PI = 3.14159265358979323846;
static const float3 LIGHT_EMISSION = float3(17.0, 12.0, 4.0);

struct Vertex { float3 position; float3 normal; };
struct Camera { uint width; uint height; uint frameIndex; uint _pad; };

[[vk::binding(0, 0)]] RaytracingAccelerationStructure scene;
[[vk::binding(1, 0)]] RWTexture2D<float4> outputImage;
[[vk::binding(2, 0)]] StructuredBuffer<Vertex> vertices;
[[vk::binding(3, 0)]] StructuredBuffer<uint> indices;
[[vk::binding(4, 0)]] StructuredBuffer<float> colors;
[[vk::binding(5, 0)]] ConstantBuffer<Camera> camera;
[[vk::binding(6, 0)]] RWStructuredBuffer<float4> accumulation;

uint pcgHash(uint value) {
    uint state = value * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

struct RNG { uint state; };
float random(inout RNG rng) {
    rng.state = pcgHash(rng.state);
    return float(rng.state) / 4294967296.0;
}

float3 sampleCosineHemisphere(float3 normal, inout RNG rng) {
    float u1 = random(rng);
    float u2 = random(rng);
    float radius = sqrt(u1);
    float angle = 2.0 * PI * u2;
    float3 up = abs(normal.y) < 0.999 ? float3(0, 1, 0) : float3(1, 0, 0);
    float3 tangent = normalize(cross(up, normal));
    float3 bitangent = cross(normal, tangent);
    return normalize(tangent * (radius * cos(angle)) +
                     bitangent * (radius * sin(angle)) +
                     normal * sqrt(max(0.0, 1.0 - u1)));
}

float3 sampleAreaLight(inout RNG rng) {
    return float3(3.43 - 1.30 * random(rng), 5.476,
                  2.27 + 1.05 * random(rng));
}

bool trace(float3 origin, float3 direction, float minDistance,
           float maxDistance, out uint primitive, out float2 barycentrics,
           out float distance) {
    RayDesc ray;
    ray.Origin = origin;
    ray.Direction = direction;
    ray.TMin = minDistance;
    ray.TMax = maxDistance;
    RayQuery<RAY_FLAG_FORCE_OPAQUE> query;
    query.TraceRayInline(scene, RAY_FLAG_NONE, 0xff, ray);
    while (query.Proceed()) {}
    if (query.CommittedStatus() != COMMITTED_TRIANGLE_HIT) {
        primitive = 0;
        barycentrics = float2(0.0);
        distance = -1.0;
        return false;
    }
    primitive = query.CommittedPrimitiveIndex();
    barycentrics = query.CommittedTriangleBarycentrics();
    distance = query.CommittedRayT();
    return true;
}

float3 triangleNormal(uint primitive, float2 bary) {
    uint base = primitive * 3;
    float3 n0 = vertices[indices[base]].normal;
    float3 n1 = vertices[indices[base + 1]].normal;
    float3 n2 = vertices[indices[base + 2]].normal;
    return normalize(n0 * (1.0 - bary.x - bary.y) +
                     n1 * bary.x + n2 * bary.y);
}

float3 triangleColor(uint primitive) {
    uint base = (primitive / 2) * 12;
    return float3(colors[base], colors[base + 1], colors[base + 2]);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void main(uint3 threadId : SV_DispatchThreadID) {
    uint2 pixel = threadId.xy;
    if (pixel.x >= camera.width || pixel.y >= camera.height) return;
    uint linearIndex = pixel.y * camera.width + pixel.x;
    RNG rng;
    rng.state = pcgHash(linearIndex + camera.frameIndex * 268435456u);
    rng.state = pcgHash(rng.state);

    float2 uv = (float2(pixel) + float2(random(rng), random(rng))) /
                float2(camera.width, camera.height);
    float aspect = float(camera.width) / float(camera.height);
    float2 screen = (uv * 2.0 - 1.0) * float2(1.0, -1.0 / aspect);
    float3 origin = float3(2.78, 2.73, -8.0);
    float3 direction = normalize(float3(screen * tan(0.6911 * 0.5), 1.0));

    float3 throughput = float3(1.0);
    float3 radiance = float3(0.0);
    [loop]
    for (uint bounce = 0; bounce <= 4; ++bounce) {
        uint primitive;
        float2 bary;
        float distance;
        if (!trace(origin, direction, 0.001, 100.0, primitive, bary, distance))
            break;
        if (primitive >= 30) {
            if (bounce == 0) radiance += throughput * LIGHT_EMISSION;
            break;
        }

        float3 position = origin + direction * distance;
        float3 normal = triangleNormal(primitive, bary);
        if (dot(normal, direction) > 0.0) normal = -normal;
        float3 albedo = triangleColor(primitive);

        float3 lightPosition = sampleAreaLight(rng);
        float3 toLight = lightPosition - position;
        float lightDistance = length(toLight);
        float3 lightDirection = toLight / lightDistance;
        float surfaceCos = dot(normal, lightDirection);
        float lightCos = lightDirection.y;
        if (surfaceCos > 0.0 && lightCos > 0.0) {
            uint shadowPrimitive;
            float2 shadowBary;
            float shadowDistance;
            bool occluded = trace(position + normal * 0.002, lightDirection,
                                  0.001, lightDistance - 0.01,
                                  shadowPrimitive, shadowBary, shadowDistance);
            if (!occluded) {
                float geometry = 1.365 * lightCos /
                                 (lightDistance * lightDistance);
                radiance += throughput * (albedo / PI) * LIGHT_EMISSION *
                            surfaceCos * geometry;
            }
        }

        if (bounce >= 2) {
            float q = max(0.05, 1.0 - max(throughput.x,
                                           max(throughput.y, throughput.z)));
            if (random(rng) < q) break;
            throughput /= 1.0 - q;
        }
        direction = sampleCosineHemisphere(normal, rng);
        origin = position + normal * 0.002;
        throughput *= albedo;
    }

    float luminance = dot(radiance, float3(0.2126, 0.7152, 0.0722));
    if (luminance > 30.0) radiance *= 30.0 / luminance;
    float3 previous = camera.frameIndex == 0 ? float3(0.0)
        : accumulation[linearIndex].xyz;
    float weight = 1.0 / float(camera.frameIndex + 1);
    float3 averaged = lerp(previous, radiance, weight);
    accumulation[linearIndex] = float4(averaged, 1.0);
    float3 mapped = 1.0 - exp(-averaged);
    outputImage[pixel] = float4(pow(max(mapped, float3(0.0)), 1.0 / 2.2), 1.0);
}
