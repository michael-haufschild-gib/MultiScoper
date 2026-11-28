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
uniform float glowIntensity; // Halo coverage next to the line
uniform float lineEdge;      // The line's half width, in half widths of the stroke quad

out vec4 fragColor;

// Convert sRGB to linear color space
// Input colors from juce::Colour are in sRGB, but we need linear for correct
// blending and tonemapping in the rendering pipeline
vec3 sRGBToLinear(vec3 srgb) {
    // Approximate sRGB to linear conversion (gamma 2.2)
    return pow(srgb, vec3(2.2));
}

void main()
{
    float dist = strokeDistance();
    if (dist >= 1.0)
        discard;
    gl_FragDepth = dist; // The segment nearest this pixel shades it (depth test LESS)

    vec3 colour = sRGBToLinear(baseColor.rgb);

    // The line, its edge anti-aliased over one pixel
    float aa = fwidth(dist);
    float line = 1.0 - smoothstep(lineEdge - aa, lineEdge + aa, dist);

    // A soft halo from the line's edge, gone by the quad's edge so the quad never shows
    float beyond = clamp((dist - lineEdge) / (1.0 - lineEdge), 0.0, 1.0);
    float halo = glowIntensity * exp(-3.0 * beyond) * (1.0 - beyond);

    // The composite blends straight alpha: alpha is coverage and stays within [0, 1]
    float coverage = max(line, halo) * opacity * baseColor.a;
    if (coverage <= 0.0)
        discard;

    // A faintly brighter centre keeps the line vivid without burning it to white
    float centre = line * (1.0 - smoothstep(0.0, lineEdge, dist));
    fragColor = vec4(colour * (1.0 + 0.25 * centre), coverage);
}
