float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float a = atan2(p.y, p.x);
float t = T * Speed;
float ring = exp(-pow((r - 0.70 - sin(a * 6.0 - t) * 0.018) * 75.0, 2.0));
float ring2 = exp(-pow((r - 0.83) * 90.0, 2.0))
            * pow(saturate(0.5 + 0.5 * sin(a * 16.0 + t * 0.9)), 2.0);
float nerve = pow(saturate(0.5 + 0.5 * sin(a * 9.0 + sin(r * 19.0 - t))), 20.0)
            * smoothstep(0.5, 0.65, r) * (1.0 - smoothstep(0.8, 0.91, r));
// Successful attack accent contracts toward the character as Pulse decays.
float returnWave = exp(-pow((r - (0.25 + Pulse * 0.62)) * 28.0, 2.0)) * Pulse;
float ink = ring * 0.3 + ring2 * 0.27 + nerve * 0.12;
float3 rgb = lerp(Tint.rgb * (0.8 + ink), float3(0.9, 0.035, 0.07), saturate(returnWave * 2.0));
return float4(rgb * Intensity, saturate(ink + returnWave * 0.5) * (1.0 - smoothstep(0.94, 1.0, r)));
