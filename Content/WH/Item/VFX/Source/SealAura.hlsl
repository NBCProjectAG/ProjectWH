float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float a = atan2(p.y, p.x);
float t = T * Speed;
float ink = 0.0;
// Six golden talismans flow up around the outside of the silhouette.
for (int i = 0; i < 6; ++i)
{
    float seed = (float)i;
    float side = (i % 2 == 0) ? -1.0 : 1.0;
    float y = frac(t * 0.20 + seed * 0.173) * 1.65 - 0.83;
    float2 q = p - float2(side * (0.60 + 0.11 * sin(seed * 2.0 + t)), y);
    float page = (1.0 - smoothstep(0.044, 0.060, abs(q.x)))
               * (1.0 - smoothstep(0.105, 0.120, abs(q.y)));
    float writing = (1.0 - smoothstep(0.006, 0.012, abs(q.x)))
                  + exp(-pow(q.y * 35.0, 2.0)) * 0.8;
    ink += page * (0.18 + saturate(writing) * 0.30) * (1.0 - smoothstep(0.65, 0.95, abs(y)));
}
float sigil = exp(-pow((r - 0.77) * 90.0, 2.0)) * pow(saturate(0.5 + 0.5 * cos(a * 12.0 - t)), 4.0);
// A single expanding seal when the kill buff first activates, rather than on every refresh.
float opening = exp(-pow((r - (0.42 + (1.0 - Pulse) * 0.5)) * 36.0, 2.0)) * Pulse;
return float4(Tint.rgb * Intensity * (0.9 + opening), saturate(ink + sigil * 0.13 + opening * 0.45));
