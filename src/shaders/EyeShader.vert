#extension GL_EXT_multiview : enable
#include "_VertexProcessing.glsl"

// [tdbe] per-material data (descriptor set 1, bound once per material). Must match the CPU side's <see cref="RenderProcess::DynamicMaterialVertexData"/>.
layout(set = 1, binding = 0) uniform DynMatVertData
{
    vec4 colorMultiplier;
    vec4 perMaterialFlags;
    int instanceCount;
} dynMatVertData;

// [tdbe] per-object data (descriptor set 2, only a buffer offset changes per drawcall). Must match the CPU side's <see cref="RenderProcess::DynamicTransformData"/>.
layout(set = 2, binding = 0) uniform DynTransformData
{
    mat4 worldMatrix;
} dynTransformData;

// [tdbe] per-frame globals (descriptor set 0, bound once per frame). Must match the CPU side's <see cref="RenderProcess::PerFrameVertexData"/>.
layout(set = 0, binding = 0) uniform PerFrameVertData
{
    mat4 handsWorldMatrixes[2];
    mat4 cameraWorldMatrixes[2];
    mat4 viewMatrixes[2];
    mat4 viewProjectonMatrixes[2];
    float ipd; 
    float time;
    int inLocomotion;
} perFrameVertData;

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inColor;
layout(location = 3) in vec2 uv;

layout(location = 0) out vec3 normal; // In world space
layout(location = 1) out vec4 color;
layout(location = 2) out vec2 uvCoords;
layout(location = 3) out vec3 cyclopsNoiseSeed;
layout(location = 4) out vec3 fragWorldPos;
layout(location = 5) flat out vec3 cameraPos;
layout(location = 6) flat out int glInstanceIndex;

void main()
{
    mat4 wmatr = dynTransformData.worldMatrix;
    glInstanceIndex = 0;
    // [tdbe] this is very basic optional instancing for demo purposes
    if(dynMatVertData.instanceCount > 1)
    {
        glInstanceIndex = gl_InstanceIndex;
    }
    vec4 wpos = wmatr * vec4(inPosition, 1.0);
    normal = (dynTransformData.worldMatrix * vec4(inNormal, 0.0)).xyz;
    uvCoords = uv;

    cameraPos = perFrameVertData.cameraWorldMatrixes[gl_ViewIndex][3].xyz;
    color.rgb = inColor * dynMatVertData.colorMultiplier.rgb;
    color.a = dynMatVertData.colorMultiplier.a;
    dislocateForChaperone(  perFrameVertData.inLocomotion,
                            1.0,
                            perFrameVertData.cameraWorldMatrixes[gl_ViewIndex],
                            wpos.xyz, 
                            normal,
                            color.rgb,
                            color.a);
    gl_Position = perFrameVertData.viewProjectonMatrixes[gl_ViewIndex] * wpos;
    fragWorldPos = wpos.xyz;

    mat4 vpc = perFrameVertData.viewProjectonMatrixes[0];
    cyclopsNoiseSeed = (vpc * wpos).xyz;
    //cyclopsNoiseSeed.x -= 0.4;
    //cyclopsNoiseSeed.y += 0.2;
}