#extension GL_EXT_multiview : enable

// [tdbe] per-material data (descriptor set 1, bound once per material). Must match the CPU side's <see cref="RenderProcess::DynamicMaterialVertexData"/>.
layout(set = 1, binding = 0) uniform DynMatVertData
{
    vec4 colorMultiplier;
    vec4 perMaterialFlags;// [tdbe] w: make the object very close to our face, as far as the projected depth position is concerned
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
layout(location = 1) flat out vec4 color;
layout(location = 2) out vec2 uvCoords;
layout(location = 3) out vec3 fragWorldPos;
layout(location = 4) flat out vec3 cameraPos;

void main()
{
    const vec4 wpos = dynTransformData.worldMatrix * vec4(inPosition, 1.0);
    gl_Position = perFrameVertData.viewProjectonMatrixes[gl_ViewIndex] * dynTransformData.worldMatrix * vec4(inPosition, 1.0);
    if(dynMatVertData.perMaterialFlags.w < 1.0)
        gl_Position.z *= dynMatVertData.perMaterialFlags.w; // [tdbe] make the object very close to our face, as far as the projected depth position is concerned
    fragWorldPos = wpos.xyz;
    cameraPos = perFrameVertData.cameraWorldMatrixes[gl_ViewIndex][3].xyz;
  
    normal = (dynTransformData.worldMatrix * vec4(inNormal, 0.0)).xyz;
    uvCoords = uv;
    // [tdbe] remove the "flat out" and "flat in" from color definitions if you're actually using vertex colors etc.
    color.rgb = inColor * dynMatVertData.colorMultiplier.rgb;
    color.a *= dynMatVertData.colorMultiplier.a;
}