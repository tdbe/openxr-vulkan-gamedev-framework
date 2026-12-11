#extension GL_EXT_multiview : enable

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

layout(location = 0) out vec3 fragWorldPos; // [tdbe] position in world space
layout(location = 1) flat out vec4 color;
layout(location = 2) out vec2 uvCoords;
layout(location = 3) flat out vec4 objPosition; // [tdbe] mesh position
layout(location = 4) flat out vec4 objRot; // [tdbe] mesh rotation
layout(location = 5) flat out int glViewIndex;
layout(location = 6) out vec3 cyclopsNoiseSeed;

void main()
{
    const vec4 wpos = dynTransformData.worldMatrix * vec4(inPosition, 1.0);
    gl_Position = perFrameVertData.viewProjectonMatrixes[gl_ViewIndex] * wpos;
    mat4 vpc = perFrameVertData.viewProjectonMatrixes[0];
    cyclopsNoiseSeed = (vpc * wpos).xyz;
    fragWorldPos = wpos.xyz;
    uvCoords = uv;
    objPosition = vec4(dynTransformData.worldMatrix[3].x, dynTransformData.worldMatrix[3].y, dynTransformData.worldMatrix[3].z, 1);
    glViewIndex = gl_ViewIndex;
    
    // [tdbe] this will only work for 180 degrees (e.g. -90 to 90):
    //objRot.x = acos(( normalize(dynTransformData.worldMatrix[0]).x + normalize(dynTransformData.worldMatrix[1]).y + normalize(dynTransformData.worldMatrix[2]).z - 1)/2);
    
    mat4 rotMat = dynTransformData.worldMatrix;
    rotMat[0] = normalize(rotMat[0]);// [tdbe] normalize to get rid of the object scale
    rotMat[1] = normalize(rotMat[1]);
    rotMat[2] = normalize(rotMat[2]);
    rotMat[3] = vec4(0,0,0,1);// [tdbe] get rid of translation
    vec4 quatFromMat = vec4(0);
    quatFromMat.w = sqrt(1 + rotMat[0].x + rotMat[1].y + rotMat[2].z) / 2;
    quatFromMat.x = (rotMat[2].y - rotMat[1].z)/( 4 * quatFromMat.w);
    quatFromMat.y = (rotMat[0].z - rotMat[2].x)/( 4 * quatFromMat.w);
    quatFromMat.z = (rotMat[1].x - rotMat[0].y)/( 4 * quatFromMat.w);
    objRot = quatFromMat;

    objPosition.w = length(dynTransformData.worldMatrix[0].xyz);// [tdbe] scale; we assume scale is the same on all axies
    objPosition.w /= 256; // [tdbe] todo: hack: the default scale is 256 in main.cpp

    // [tdbe] remove the "flat out" and "flat in" from color definitions if you're actually using vertex colors etc.
    color.rgb = inColor * dynMatVertData.colorMultiplier.xyz;
    color.a = dynMatVertData.colorMultiplier.a;
}