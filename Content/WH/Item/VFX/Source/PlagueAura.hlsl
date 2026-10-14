float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float t = T * Speed;
float a = atan2(p.y, p.x);
float warp = sin(p.y * 13.0 + t * 1.7) * 0.04;
float cloud = saturate(0.5 + 0.25 * sin(p.x * 13.0 + warp * 12.0 + sin(p.y * 9.0 + t * 1.4))
             + 0.25 * cos(p.x * 22.0 + sin(p.y * 17.0 + t * 2.0)));
float envelope = smoothstep(0.32, 0.58, r) * (1.0 - smoothstep(0.78, 1.0, r));
float soot = pow(saturate(0.5 + 0.5 * sin(p.x * 83.0 + sin(p.y * 71.0 + t * 4.0))), 18.0);
float trail = (0.5 + 0.5 * sin(a * 7.0 + p.y * 12.0 + t * 1.6));
float ash = envelope * (cloud * (0.35 + trail * 0.65) * 0.38 + soot * 0.18);
float beat = pow(saturate(0.5 + 0.5 * cos(t * 6.2831853)), 8.0);
float3 rgb = lerp(Tint.rgb, float3(0.62, 0.55, 0.50), 0.35 + soot * 0.5);
return float4(rgb * Intensity * (0.8 + beat * 0.35), ash);
