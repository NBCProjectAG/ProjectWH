float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float a = atan2(p.y, p.x);
float t = T * Speed;
// Segmented perimeter and inward-moving waves distinguish suppression from cracked purple runes.
float sector = frac((a + 3.14159265) * (32.0 / 6.2831853));
float dash = smoothstep(0.06, 0.14, sector) * (1.0 - smoothstep(0.72, 0.86, sector));
float edge = exp(-pow((r - 0.977) * 170.0, 2.0)) * (0.28 + dash * 0.72);
float rail = exp(-pow((r - 0.91) * 125.0, 2.0)) * dash;
float bands = pow(saturate(0.5 + 0.5 * cos(r * 29.0 + t * 3.0)), 16.0);
float wave = bands * smoothstep(0.22, 0.42, r) * (1.0 - smoothstep(0.85, 0.92, r));
float lane = pow(saturate(0.5 + 0.5 * cos(a * 8.0)), 12.0);
float tracer = wave * (0.22 + lane * 0.78);
float bracket = exp(-pow((r - 0.86) * 65.0, 2.0)) * lane;
float pulse = 0.87 + 0.13 * sin(t * 1.8);
float ink = (edge + rail * 0.38 + tracer * 0.40 + bracket * 0.32) * pulse;
float mask = 1.0 - smoothstep(0.988, 1.0, r);
float alpha = saturate(ink * 0.64) * mask;
return float4(Tint.rgb * (0.65 + ink * 1.8) * Intensity, alpha);
