#version 330 core
in vec2 vLocal;
flat in float vLength;

// Distance from the segment in half-widths: 0 on it, 1 at the stroke's edge.
// Past either end it is the distance to that end, so caps and joins are round.
float strokeDistance()
{
    float beyondEnds = vLocal.x - clamp(vLocal.x, 0.0, vLength);
    return length(vec2(beyondEnds, vLocal.y));
}

uniform vec4 baseColor;
uniform float opacity;
uniform float glowIntensity;
uniform float geometryScale;

out vec4 fragColor;

// Convert sRGB to linear color space
// Input colors from juce::Colour are in sRGB, but we need linear for correct
// blending and tonemapping in the rendering pipeline
vec3 sRGBToLinear(vec3 srgb) {
    return pow(srgb, vec3(2.2));
}

void main()
{
    float dist = strokeDistance();
    if (dist >= 1.0)
        discard;
    gl_FragDepth = dist; // The segment nearest this pixel shades it (depth test LESS)
    float d = dist * geometryScale;

    // --- Hyperbolic Glow (Soft Electric) ---
    // Falloff < 1.0 makes the tail very long (gaseous)
    float glowRadius = 0.25;
    float glowFalloff = 0.9;
    // Add small epsilon to prevent singularity
    float glow = pow(glowRadius / (d + 0.05), glowFalloff);

    // Fade out by the stroke's edge, so the quad's boundary never shows as a band
    glow *= glowIntensity * (1.0 - smoothstep(0.0, 1.0, dist));

    // --- Hot Core ---
    // Thinner core, sharp falloff
    float coreThickness = 0.2;
    float core = 1.0 - smoothstep(0.0, coreThickness, d);
    core = pow(core, 4.0); // Sharpen the core peak

    // Core Brightness (HDR)
    // We use a very high value so it survives the bloom threshold easily
    vec3 coreColor = vec3(8.0) * core;

    // --- Color Mixing ---
    // Convert sRGB input to linear for correct color operations
    vec3 rgb = sRGBToLinear(baseColor.rgb);

    // The core should be "hot" (desaturated towards white) but still retain tint
    // Mix 30% color, 70% white for the core
    vec3 hotCore = mix(vec3(1.0), rgb, 0.3) * coreColor;

    // The glow is pure color
    vec3 glowColor = rgb * glow;

    // Combine (HDR output in linear space)
    vec3 finalColor = (hotCore + glowColor) * opacity;

    // --- Output ---
    // The composite blends straight alpha. Brightness becomes coverage, so the haze fades into
    // whatever is behind it instead of painting over it; the HDR core stays fully covering.
    // Output in linear space - blit shader will tonemap and apply gamma
    float coverage = clamp(max(max(finalColor.r, finalColor.g), finalColor.b), 0.0, 1.0);
    if (coverage <= 0.0)
        discard;
    fragColor = vec4(finalColor / coverage, coverage);
}
