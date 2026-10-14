float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float t = T * Speed;
float n = clamp(Stacks, 0.0, 5.0);
float ink = 0.0;
// Two sealed page fragments per stack: the count grows visibly from two to ten.
for (int i = 0; i < 10; ++i)
{
    float seed = (float)i;
    float enabled = step(seed + 0.5, n * 2.0);
    float angle = seed * 2.399963 + t * 0.12;
    float2 centre = float2(cos(angle), sin(angle)) * (0.68 + 0.07 * sin(seed * 1.7 + t));
    float2 q = p - centre;
    float c = cos(angle * 0.35), s = sin(angle * 0.35);
    q = float2(q.x * c - q.y * s, q.x * s + q.y * c);
    float page = (1.0 - smoothstep(0.05, 0.065, abs(q.x)))
               * (1.0 - smoothstep(0.08, 0.095, abs(q.y)));
    float edge = smoothstep(0.038, 0.05, abs(q.x)) + smoothstep(0.065, 0.08, abs(q.y));
    float glyph = exp(-pow(q.x * 120.0, 2.0))
                + pow(saturate(0.5 + 0.5 * cos(q.y * 130.0)), 14.0) * 0.65;
    ink += enabled * page * (0.09 + saturate(edge) * 0.23 + saturate(glyph) * 0.29);
}
float a = atan2(p.y, p.x);
float rail = exp(-pow((r - 0.86) * 95.0, 2.0)) * pow(saturate(0.5 + 0.5 * sin(a * 20.0 - t)), 6.0);
float alpha = saturate(ink + rail * (0.06 + n * 0.025));
return float4(Tint.rgb * Intensity * (0.75 + n * 0.09), alpha);
