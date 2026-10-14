float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float a = atan2(p.y, p.x);
float t = T * Speed;
float cutoff = 1.0 - smoothstep(0.97, 1.0, r);
float smoke = (0.5 + 0.5 * sin(a * 8.0 + sin(r * 23.0 - t * 1.2)))
            * (0.5 + 0.5 * cos(a * 17.0 - r * 13.0 + t));
float ragged = 0.90 + sin(a * 19.0 + sin(a * 7.0 + t)) * 0.025;
float edge = exp(-pow((r - ragged) * 62.0, 2.0));
float split = pow(saturate(0.5 + 0.5 * sin(a * 11.0 + sin(r * 18.0 + t * 0.5))), 32.0)
            * smoothstep(0.25, 0.45, r) * (1.0 - smoothstep(0.82, 0.94, r));
float beat = pow(saturate(0.5 + 0.5 * cos(t * 6.2831853)), 8.0);
float ink = edge * (0.35 + smoke * 0.7) + split * 0.5;
float alpha = (ink * (0.42 + beat * 0.3) + smoke * 0.06 * smoothstep(0.5, 0.85, r)) * cutoff;
float3 rgb = lerp(Tint.rgb, float3(0.42, 0.28, 0.25), smoke * 0.45);
return float4(rgb * Intensity * (0.8 + ink * 2.0 + beat * 0.6), saturate(alpha));
