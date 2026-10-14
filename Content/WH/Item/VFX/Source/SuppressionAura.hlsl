float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float a = atan2(p.y, p.x);
float t = T * Speed;
// A restrained interference halo with an empty centre, behind the character.
float rr = r + sin(a * 6.0 + t) * 0.025;
float envelope = smoothstep(0.48, 0.62, rr) * (1.0 - smoothstep(0.82, 1.0, rr));
float arcs = pow(saturate(0.5 + 0.5 * sin(a * 10.0 - t * 0.8)), 3.0);
float band = exp(-pow((rr - 0.76) * 35.0, 2.0));
float interference = pow(saturate(0.5 + 0.5 * cos(rr * 65.0 + t * 2.4 + sin(a * 12.0))), 8.0);
float scan = pow(saturate(0.5 + 0.5 * sin(p.y * 85.0 + t * 2.0)), 6.0);
float ink = envelope * (band * arcs * 0.30 + interference * 0.14 + scan * arcs * 0.035);
float alpha = ink * (0.85 + 0.15 * sin(t * 2.0));
return float4(Tint.rgb * Intensity * (0.8 + band * 0.35), alpha);
