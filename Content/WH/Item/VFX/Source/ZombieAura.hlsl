float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float a = atan2(p.y, p.x);
float t = T * Speed;
float warp = sin(a * 5.0 + t * 0.8) * 0.075 + sin(a * 11.0 - t * 0.6) * 0.025;
float rr = r + warp;
// Clear centre keeps the character readable; rays flow outward through a soft oval halo.
float envelope = smoothstep(0.30, 0.52, rr) * (1.0 - smoothstep(0.72, 1.0, rr));
float broad = pow(saturate(0.5 + 0.5 * sin(a * 12.0 + sin(rr * 12.0 - t * 2.0) * 1.5)), 2.0);
float fine = pow(saturate(0.5 + 0.5 * sin(a * 29.0 + sin(rr * 18.0 - t * 3.0))), 5.0);
float cloud = 0.5 + 0.5 * sin(a * 7.0 - rr * 22.0 + t * 2.6 + sin(a * 17.0 + t));
float ripple = pow(saturate(0.5 + 0.5 * sin(rr * 31.0 - t * 3.8 + sin(a * 8.0))), 3.0);
float wisps = (0.34 * broad + 0.14 * fine + 0.23 * cloud + 0.12 * ripple) * envelope;
float pulse = 0.85 + 0.15 * sin(t * 3.0);
float alpha = saturate(wisps * pulse) * 0.66;
float3 rgb = lerp(Tint.rgb * 0.55, float3(1.0, 0.075, 0.055), fine * 0.75 + ripple * 0.25);
return float4(rgb * Intensity, alpha);
