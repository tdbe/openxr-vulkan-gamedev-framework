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
layout(location = 3) out vec3 fragWorldPos;
layout(location = 4) flat out vec3 cameraPos;
layout(location = 5) flat out int glInstanceIndex;
layout(location = 6) flat out int instanceCount;

void main()
{
    mat4 worldMatrix = dynTransformData.worldMatrix;
    glInstanceIndex = 0; 
    // [tdbe] this is very basic optional instancing, so it just bakes-in a demo to cycle through metallic and roughness ranges in a 5x5 grid
    instanceCount = dynMatVertData.instanceCount;
    if(dynMatVertData.instanceCount > 1)
    {
        glInstanceIndex = gl_InstanceIndex;
        {
            int index = gl_InstanceIndex;
            int depth = int(floor(index / 25));
            worldMatrix[3].z += depth * 1.75;

            worldMatrix[0].xyz /= 1.0 + depth * 0.5;
            worldMatrix[1].xyz /= 1.0 + depth * 0.5;
            worldMatrix[2].xyz /= 1.0 + depth * 0.5;

            index = index - (depth * 25);
        
            float row = floor(index / 5);
            worldMatrix[3].x += index + index * 0.1 - row * 5.0 - row * 5.0 * 0.1;
            worldMatrix[3].y += row + row * 0.1;
            worldMatrix[3].y -= depth * 0.125;
        }
    }
    vec4 wpos = worldMatrix * vec4(inPosition, 1.0);
    normal = (worldMatrix * vec4(inNormal, 0.0)).xyz;
    uvCoords = uv;

    cameraPos = perFrameVertData.cameraWorldMatrixes[gl_ViewIndex][3].xyz;
    color.rgb = inColor * dynMatVertData.colorMultiplier.xyz;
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
}