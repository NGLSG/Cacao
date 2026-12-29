struct TestInput {
  float2 position : POSITION0;
  float2 displacement : TEXCOORD0;
  float4 color : COLOR0;
};
struct TestOutput {
  float4 position : SV_Position;
  float4 color : COLOR0;
};
[shader("vertex")]
TestOutput testVS(TestInput input) {
  TestOutput outp;
  outp.position = float4(input.position + input.displacement, 0, 1);
  outp.color = input.color;
  return outp;
}
[shader("fragment")]
float4 testPS(TestOutput input) : SV_Target0 {
  return input.color;
}
