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
layout(location = 5) flat out vec3 lightDir;
layout(location = 6) flat out int lightIndex;

void main()
{
    vec4 wpos = dynTransformData.worldMatrix * vec4(inPosition, 1.0);
    normal = (dynTransformData.worldMatrix * vec4(inNormal, 0.0)).xyz;
    uvCoords = uv;

    float lightYScale = length(dynTransformData.worldMatrix[1].xyz);// [tdbe] tentacle thickness at thinnest point, in meters (x == y)
    // [tdbe] tentacle length, in meters
    float lightZScale = length(dynTransformData.worldMatrix[2].xyz);
    vec3 lightZForward = (dynTransformData.worldMatrix[2].xyz / lightZScale);
    vec3 tentacleLineStartWs = dynTransformData.worldMatrix[3].xyz - lightZForward * 4.0;// [tdbe] centre pos minus half length
    vec3 tentacleLineEndWs = dynTransformData.worldMatrix[3].xyz + lightZForward * 4.0;
    vec3 tentacleLineStartEndWs = tentacleLineEndWs - tentacleLineStartWs;
    vec3 vertexWposOnTentacleLine = projectPointOnLine_vert(wpos.xyz, tentacleLineStartWs, tentacleLineStartEndWs);
    // [tdbe] we push the current vertex position away from the tentacle line, the most at its base the least at its tip.
    vec3 dirFromLinePointToVertex = normalize(wpos.xyz - vertexWposOnTentacleLine);
    // [tdbe] there's an obvious problem with this: it's not the MRP, it's the actual correct P. So it slightly doesn't match the light's version of this point.
    float distFromTentacleLineBaseNorm = distance(vertexWposOnTentacleLine, tentacleLineStartWs) / (lightZScale);
    float tentacleThiccRadius = lightYScale * 10.0;
    wpos.xyz += dirFromLinePointToVertex * pow(1.0 - distFromTentacleLineBaseNorm, 2.0) * tentacleThiccRadius;
    // [tdbe] now we bend the tentacle light mesh up and down with time in a wiggle animation.
    // (we need to bend, as in rotate, the vertex, not just displace up and down)
    wpos.xyz = tentacleMovement_vert(1.0 + gl_InstanceIndex, wpos.xyz, vec3(3.62, 2.5, -9.95), distFromTentacleLineBaseNorm, lightZScale, perFrameVertData.time, normalize(lightZForward), 0.35);

    cameraPos = perFrameVertData.cameraWorldMatrixes[gl_ViewIndex][3].xyz;
    color.rgb = inColor * dynMatVertData.colorMultiplier.xyz;
    color.a = dynMatVertData.colorMultiplier.a;
    dislocateForChaperone(  perFrameVertData.inLocomotion,
                            1.0,
                            perFrameVertData.cameraWorldMatrixes[gl_ViewIndex],
                            wpos.xyz,
                            normal,
                            color.rgb,
                            color.a
                            );

    gl_Position = perFrameVertData.viewProjectonMatrixes[gl_ViewIndex] * wpos;
    fragWorldPos = wpos.xyz;
    lightDir = normalize(dynTransformData.worldMatrix[2].xyz);// [tdbe] mesh forward is tube light forward in case it's a tube light or some length focused area light
    if(dynMatVertData.instanceCount == 1)
    {
        // [tdbe] todo: quick demoscene data connection; improve.
        // 1. this assumes the first light is the directional light, the next ones are tube lights, and anything else follows, and any light that doesn't have a Light mesh (light fixture (this shader)) is at the very end regardless of type.
        // 2. And gl_InstanceIndex is hijacked to know in the shader the #'th mesh rendered with this material. So it's nth mesh rendered with a specific material, and it has a light component.
        // For 1. and 2. to align, you must assume all light entities with a light fixture mesh have a single material with this shader.
        lightIndex = 1 + int(gl_InstanceIndex);  
        //if(lightIndex == 7)
        //    lightIndex = -1;
    }
}