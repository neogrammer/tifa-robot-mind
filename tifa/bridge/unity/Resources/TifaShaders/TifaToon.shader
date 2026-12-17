// Tifa on the Quest 10: the look of every thing, person and Tifa herself, in
// the style of the user's MegaVRMan game (its Guide shader, HallwayBlaster).
//
// Each face is shaded in one of four flat tones from a key light that sits up
// and to one side of whoever is looking (so a thing's front is always lit,
// whichever way it faces), and every edge of every face is inked with a dark
// line a pixel or two wide. The mesh (TifaShapes) gives each corner its colour
// (alpha: how much it glows; a glowing face is shown bright and never inked)
// and, in its second texture channel, where it sits in its triangle (xyz, for
// the ink) and whether it is a drawn face's eyes, brows or mouth (w).
//
// _TifaEyeView is a global set to 1 while her own eye camera renders
// (TifaEyes.RenderColor) and 0 otherwise: her camera sees the things as they
// are, without the ink a drawing adds, and people's heads without the drawn
// eyes and mouth (a face finder made for real faces misreads drawn ones; she
// knows people by the body's word for their face, as before).
// _Tint multiplies the colour (a part that changes colour: her battery's light).
Shader "Tifa/Toon"
{
    Properties
    {
        _InkColor ("Ink", Color) = (0.06, 0.07, 0.15, 1)
        _Ink ("Ink width (pixels)", Range(0.5, 4)) = 1.4
        _Tint ("Tint", Color) = (1, 1, 1, 1)
        _Glow ("Extra glow", Range(0, 1)) = 0
    }

    SubShader
    {
        Tags { "RenderType" = "Opaque" "Queue" = "Geometry" "RenderPipeline" = "UniversalPipeline" "IgnoreProjector" = "True" }
        LOD 100

        HLSLINCLUDE
        #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Core.hlsl"

        CBUFFER_START(UnityPerMaterial)
            half4 _InkColor;
            half _Ink;
            half4 _Tint;
            half _Glow;
        CBUFFER_END

        float _TifaEyeView;
        ENDHLSL

        Pass
        {
            Name "Toon"
            Cull Back
            ZWrite On
            ZTest LEqual

            HLSLPROGRAM
            #pragma target 3.0
            #pragma vertex ToonVertex
            #pragma fragment ToonFragment
            #pragma multi_compile_instancing

            struct Attributes
            {
                float4 positionOS : POSITION;
                float3 normalOS : NORMAL;
                half4 color : COLOR;
                float4 edge : TEXCOORD1;
                UNITY_VERTEX_INPUT_INSTANCE_ID
            };

            struct Varyings
            {
                float4 positionCS : SV_POSITION;
                float3 edge : TEXCOORD0;
                half4 color : TEXCOORD1;
                half tone : TEXCOORD2;
                half face : TEXCOORD3;
                UNITY_VERTEX_INPUT_INSTANCE_ID
                UNITY_VERTEX_OUTPUT_STEREO
            };

            Varyings ToonVertex(Attributes input)
            {
                Varyings output = (Varyings)0;
                UNITY_SETUP_INSTANCE_ID(input);
                UNITY_TRANSFER_INSTANCE_ID(input, output);
                UNITY_INITIALIZE_VERTEX_OUTPUT_STEREO(output);

                VertexPositionInputs positions = GetVertexPositionInputs(input.positionOS.xyz);
                float3 n = normalize(TransformObjectToWorldNormal(input.normalOS));

                // The key light: toward the viewer, up, and a little to their left.
                float3 camRight = UNITY_MATRIX_V[0].xyz;
                float3 camUp = UNITY_MATRIX_V[1].xyz;
                float3 camBack = UNITY_MATRIX_V[2].xyz;
                float3 key = normalize(camBack * 0.62 + camUp * 0.62 - camRight * 0.42);
                half lit = dot(n, key);
                half tone = lit > 0.72h ? 1.0h : (lit > 0.33h ? 0.84h : (lit > -0.05h ? 0.68h : 0.52h));

                output.positionCS = positions.positionCS;
                output.edge = input.edge.xyz;
                output.color = input.color * _Tint;
                output.tone = tone;
                output.face = input.edge.w;
                return output;
            }

            half4 ToonFragment(Varyings input) : SV_Target
            {
                UNITY_SETUP_INSTANCE_ID(input);
                UNITY_SETUP_STEREO_EYE_INDEX_POST_VERTEX(input);

                // A drawn face is not there for her own eyes.
                clip(0.5 - input.face * _TifaEyeView);

                // How near this point is to each inked edge of its face, in pixels.
                float3 d = input.edge;
                float3 w = max(fwidth(d), 1e-5);
                float3 px = d / w;
                float nearest = min(px.x, min(px.y, px.z));
                half ink = 1.0h - smoothstep(_Ink * 0.5h, _Ink, nearest);
                // A face only a few pixels across would be all ink: let the ink go first.
                float widest = max(max(fwidth(d.x), fwidth(d.y)), fwidth(d.z));
                half across = 1.0h / max(widest, 1e-5);
                ink *= saturate((across - 6.0h) / 10.0h);
                ink *= 1.0h - (half)_TifaEyeView;

                half glow = saturate(input.color.a + _Glow);
                half3 colour = input.color.rgb * input.tone;
                colour = lerp(colour, input.color.rgb * 1.25h, glow);
                colour = lerp(colour, _InkColor.rgb, ink * (1.0h - glow));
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
                float4 edge : TEXCOORD1;
                UNITY_VERTEX_INPUT_INSTANCE_ID
            };

            struct DepthVaryings
            {
                float4 positionCS : SV_POSITION;
                half face : TEXCOORD0;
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
                output.face = input.edge.w;
                return output;
            }

            half DepthFragment(DepthVaryings input) : SV_Target
            {
                UNITY_SETUP_INSTANCE_ID(input);
                UNITY_SETUP_STEREO_EYE_INDEX_POST_VERTEX(input);
                clip(0.5 - input.face * _TifaEyeView);
                return 0;
            }
            ENDHLSL
        }
    }

    FallBack Off
}
