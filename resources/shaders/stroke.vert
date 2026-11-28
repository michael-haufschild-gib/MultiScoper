#version 330 core
// A polyline stroke, one quad per segment drawn instanced (WaveformShader::drawStroke).
// pointA and pointB are the segment's ends: the same point buffer read at offsets 0 and
// 1. gl_VertexID 0..3 picks the quad corner as a triangle strip. The quad reaches
// halfWidth past both ends and to both sides, so a round cap or join fits inside it.
in vec2 pointA;
in vec2 pointB;

uniform mat4 projection;
uniform float halfWidth;

// Where the fragment is in the segment's frame, in half-widths: x along from pointA, y across
out vec2 vLocal;
// The segment's length in half-widths
flat out float vLength;

void main()
{
    vec2 delta = pointB - pointA;
    float len = length(delta);
    vec2 along = len > 1e-4 ? delta / len : vec2(1.0, 0.0);
    vec2 across = vec2(-along.y, along.x);

    float alongOffset = gl_VertexID < 2 ? -halfWidth : len + halfWidth;
    float acrossOffset = (gl_VertexID & 1) == 0 ? -halfWidth : halfWidth;

    gl_Position = projection * vec4(pointA + (along * alongOffset) + (across * acrossOffset), 0.0, 1.0);
    vLocal = vec2(alongOffset, acrossOffset) / halfWidth;
    vLength = len / halfWidth;
}
