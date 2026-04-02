#include "Common.hlsli"

Texture2D albedoTexture		: register(t0);
Texture2D normalTexture		: register(t1);
Texture2D materialTexture	: register(t2);
Texture2D fxTexture			: register(t3);

PARAMERTERS
{
    Color3 Color;
}
//
GBufferOutput main(ModelVertexToPixel input)
{
    float dotX = abs(dot(input.normal, float3(1.f, 0.f, 0.f)));
    float dotY = abs(dot(input.normal, float3(0.f, 1.f, 0.f)));
    float dotZ = abs(dot(input.normal, float3(0.f,0.f,1.f)));

    float2 uv;

    float3 tangent;
    float3 binormal;

    if (dotX > dotY && dotX > dotZ)
    {
        uv = input.worldPosition.zy;
        tangent = normalize(cross(input.normal, float3(0.f, 1.f, 0.f)));
        binormal = cross(tangent, input.normal);
    }
	else
	{
		if (dotY > dotX && dotY > dotZ)
		{
            uv = input.worldPosition.zx;
            tangent = normalize(cross(input.normal, float3(1.f, 0.f, 0.f)));
            binormal = cross(tangent, input.normal);
        }
		else
		{
            uv = input.worldPosition.xy;
            tangent = normalize(cross(input.normal, float3(0.f, 1.f, 0.f)));
            binormal = cross(tangent, input.normal);
        }
	}

    float4 albedo = albedoTexture.Sample(samplerBW, uv);
    float3 normal = normalTexture.Sample(samplerBW, uv).xyz;
    float4 material = materialTexture.Sample(samplerBW, uv);
    float4 fx = 0.f;
	
    normal.xy = 2.0f * normal.xy - 1.0f;
    normal.z = sqrt(1 - saturate(normal.x * normal.x + normal.y * normal.y));
    normal = normalize(normal);

    float3x3 TBN = float3x3(
		normalize(tangent.xyz),
		normalize(binormal.xyz),
		normalize(input.normal.xyz)
		);

	TBN = transpose(TBN);
	float3 pixelNormal = normalize(mul(TBN, normal));
	
	GBufferOutput gbuffer;
	gbuffer.Position	= input.worldPosition;
    gbuffer.Albedo.rgb = Color * albedo;
    gbuffer.Albedo.a = 1.f;
	gbuffer.WorldNormal = float4(0.5f * pixelNormal + 0.5f, 1.0f);
	gbuffer.LocalNormal = float4(0.5f * normalize(input.normal.xyz) + 0.5f, 1.0f);
    gbuffer.Material 	= float4(material.r, material.g, material.b, 1.0f);
    gbuffer.Emissive	= float4(0.0f, 0.0f, 0.0f, 0.0f);
    gbuffer.StaticLayer = uint2(MeshInstanceBuffer[input.instanceId].isStatic, MeshInstanceBuffer[input.instanceId].layer);

	return gbuffer;
}