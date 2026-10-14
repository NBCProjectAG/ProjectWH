float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float a = atan2(p.y, p.x);
float t = T * Speed;
float boundary = exp(-pow((r - 0.94) * 135.0, 2.0));
float innerRing = exp(-pow((r - 0.80) * 105.0, 2.0));
float outerFade = 1.0 - smoothstep(0.96, 1.0, r);
float wave = 0.55 + 0.45 * sin(a * 9.0 - r * 19.0 + t * 1.4);
float mist = (0.5 + 0.5 * sin(p.x * 17.0 + sin(p.y * 11.0 - t)))
           * (0.5 + 0.5 * sin(p.y * 20.0 + sin(p.x * 9.0 + t * 0.7)));
float crack = pow(saturate(0.5 + 0.5 * sin(a * 13.0 + sin(r * 21.0 - t) * 0.65)), 24.0)
            * smoothstep(0.13, 0.30, r) * (1.0 - smoothstep(0.70, 0.79, r));
// Twenty moving, broken rune strokes between two range rings.
float segment = frac((a + 3.14159265) * (20.0 / 6.2831853));
float rune = (1.0 - smoothstep(0.12, 0.22, abs(segment - 0.5)))
           * exp(-pow((r - 0.87) * 45.0, 2.0));
float pulse = 0.78 + 0.22 * sin(t * 2.0);
float ink = (boundary + innerRing * 0.48 + rune * 0.65 + crack * wave * 0.40) * pulse;
float alpha = saturate(ink * 0.70 + mist * 0.08 * smoothstep(0.15, 0.55, r)) * outerFade;
float3 rgb = Tint.rgb * (0.8 + ink * 2.8) * Intensity;
return float4(rgb, alpha);
