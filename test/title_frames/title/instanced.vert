#version 450
#extension GL_ARB_shading_language_420pack: enable
layout(location = 0) in vec2 aPos;
layout(location = 0) out vec4 vColour;
layout(binding = 0) uniform Placement
{
    vec4 uOrigin;
    vec4 uStep;
};
void main()
{
    float i = float(gl_InstanceID);
    vColour = vec4(0.25 * (i + 1.0), 1.0 - 0.25 * i, 0.5, 1.0);
    gl_Position = vec4(uOrigin.xy + aPos + uStep.xy * i, 0.0, 1.0);
}
