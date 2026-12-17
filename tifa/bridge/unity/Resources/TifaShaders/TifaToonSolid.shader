// Tifa on the Quest 10: the building's walls, floors and stairs in the same
// four flat tones as the things (TifaToon.shader), from one colour a
// material: no vertex colours, no ink. Floors (faces looking up) are laid in
// tiles with grout lines; walls (faces looking sideways) have a darker
// baseboard along the floor of every story (the globals _TifaGround, the
// lobby's floor, and _TifaStory, a story's height, set by TifaBuilding).
Shader "Tifa/ToonSolid"
{
    Properties
    {
        _BaseColor ("Colour", Color) = (1, 1, 1, 1)
        _Tile ("Floor tile (m)", Float) = 0.6
        _Board ("Baseboard (m)", Float) = 0.12
    }

    SubShader
    {
        Tags { "RenderType" = "Opaque" "Queue" = "Geometry" "RenderPipeline" = "UniversalPipeline" "IgnoreProjector" = "True" }
        LOD 100

        HLSLINCLUDE
        #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Core.hlsl"

        CBUFFER_START(UnityPerMaterial)
            half4 _BaseColor;
            float _Tile;
            float _Board;
        CBUFFER_END

        float _TifaGround;
        float _TifaStory;
        ENDHLSL

        Pass
        {
            Name "ToonSolid"
            Cull Back
            ZWrite On
            ZTest LEqual

            HLSLPROGRAM
            #pragma target 3.0
            #pragma vertex SolidVertex
            #pragma fragment SolidFragment
            #pragma multi_compile_instancing

            struct Attributes
            {
                float4 positionOS : POSITION;
                float3 normalOS : NORMAL;
                UNITY_VERTEX_INPUT_INSTANCE_ID
            };

            struct Varyings
            {
                float4 positionCS : SV_POSITION;
                float3 positionWS : TEXCOORD0;
                half3 normalWS : TEXCOORD1;
                half tone : TEXCOORD2;
                UNITY_VERTEX_INPUT_INSTANCE_ID
                UNITY_VERTEX_OUTPUT_STEREO
            };

            Varyings SolidVertex(Attributes input)
            {
                Varyings output = (Varyings)0;
                UNITY_SETUP_INSTANCE_ID(input);
                UNITY_TRANSFER_INSTANCE_ID(input, output);
                UNITY_INITIALIZE_VERTEX_OUTPUT_STEREO(output);
                VertexPositionInputs positions = GetVertexPositionInputs(input.positionOS.xyz);
                float3 n = normalize(TransformObjectToWorldNormal(input.normalOS));
                float3 camRight = UNITY_MATRIX_V[0].xyz;
                float3 camUp = UNITY_MATRIX_V[1].xyz;
                float3 camBack = UNITY_MATRIX_V[2].xyz;
                float3 key = normalize(camBack * 0.62 + camUp * 0.62 - camRight * 0.42);
                half lit = dot(n, key);
                // Big walls and floors: the two darkest tones lifted a little, so a room is not gloomy.
                output.tone = lit > 0.72h ? 1.0h : (lit > 0.33h ? 0.9h : (lit > -0.05h ? 0.8h : 0.7h));
                output.positionCS = positions.positionCS;
                output.positionWS = positions.positionWS;
                output.normalWS = (half3)n;
                return output;
            }

            half4 SolidFragment(Varyings input) : SV_Target
            {
                UNITY_SETUP_INSTANCE_ID(input);
                UNITY_SETUP_STEREO_EYE_INDEX_POST_VERTEX(input);
                half3 colour = _BaseColor.rgb * input.tone;
                half3 n = normalize(input.normalWS);
                if (n.y > 0.9h)
                {
                    // Tiles: every other one a shade lighter, grout between.
                    float2 t = input.positionWS.xz / max(_Tile, 0.05);
                    float2 cell = floor(t);
                    half check = (half)abs(fmod(cell.x + cell.y, 2.0));
                    colour *= check > 0.5h ? 0.95h : 1.0h;
                    float2 f = frac(t);
                    float2 fw = max(fwidth(t), 1e-5);
                    float2 edge = min(f, 1.0 - f) / fw;
                    half grout = saturate((half)min(edge.x, edge.y) - 0.6h);
                    colour *= lerp(0.82h, 1.0h, grout);
                }
                else if (abs(n.y) < 0.3h)
                {
                    float story = max(_TifaStory, 0.0);
                    float above = story > 0.5 ? fmod(input.positionWS.y - _TifaGround + story * 100.0, story) : input.positionWS.y - _TifaGround;
                    if (above < _Board) colour *= 0.6h;
                    else if (above < _Board + 0.015) colour *= 1.12h;
                }
                return half4(colour, 1.0h);
            }
            ENDHLSL
        }

        Pass
        {
            Name "DepthOnly"
            Tags { "LightMode" = "DepthOnly" }
            ZWrite On
            ColorMask R
            Cull Back

            HLSLPROGRAM
            #pragma target 2.0
            #pragma vertex DepthVertex
            #pragma fragment DepthFragment
            #pragma multi_compile_instancing

            struct DepthAttributes
            {
                float4 positionOS : POSITION;
                UNITY_VERTEX_INPUT_INSTANCE_ID
            };

            struct DepthVaryings
            {
                float4 positionCS : SV_POSITION;
                UNITY_VERTEX_INPUT_INSTANCE_ID
                UNITY_VERTEX_OUTPUT_STEREO
            };

            DepthVaryings DepthVertex(DepthAttributes input)
            {
                DepthVaryings output = (DepthVaryings)0;
                UNITY_SETUP_INSTANCE_ID(input);
                UNITY_TRANSFER_INSTANCE_ID(input, output);
                UNITY_INITIALIZE_VERTEX_OUTPUT_STEREO(output);
                output.positionCS = TransformObjectToHClip(input.positionOS.xyz);
                return output;
            }

            half DepthFragment(DepthVaryings input) : SV_Target
            {
                UNITY_SETUP_INSTANCE_ID(input);
                UNITY_SETUP_STEREO_EYE_INDEX_POST_VERTEX(input);
                return 0;
            }
            ENDHLSL
        }
    }

    FallBack Off
}
