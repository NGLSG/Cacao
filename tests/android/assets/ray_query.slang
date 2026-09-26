[[vk::binding(0, 0)]] RaytracingAccelerationStructure scene;
[[vk::binding(1, 0)]] RWStructuredBuffer<uint> results;

[shader("compute")]
[numthreads(2, 1, 1)]
void main(uint3 threadId : SV_DispatchThreadID)
{
    RayDesc ray;
    ray.Origin = threadId.x == 0 ? float3(0.25, 0.25, 0.0) : float3(2.0, 2.0, 0.0);
    ray.Direction = float3(0.0, 0.0, 1.0);
    ray.TMin = 0.001;
    ray.TMax = 10.0;

    RayQuery<RAY_FLAG_FORCE_OPAQUE> query;
    query.TraceRayInline(scene, RAY_FLAG_NONE, 0xff, ray);
    while (query.Proceed()) {}
    results[threadId.x] = query.CommittedStatus() == COMMITTED_TRIANGLE_HIT ? 1 : 0;
}
