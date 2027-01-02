#pragma once
// Where each pixel was in the last frame. The game has no such picture of its own, so it is
// worked out from the camera, and checked against what really stands in both frames.
//  1. The camera's movement, for everything that stands still. It is kept whenever colour and
//     distance agree, with room for the sub-pixel movement: never "corrected" by noise.
//  2. No movement on screen, for what the camera follows: the player and the car being driven.
//  3. A search around both, for people and traffic.
// What fits nowhere is marked, and FSR takes it from the new frame instead of smearing it.
namespace IV6Amd {
inline const char* motionSource = R"(
sampler2D viewDistance : register(s0);
sampler2D currentColor : register(s1);
sampler2D previousColor : register(s2);
sampler2D previousDepth : register(s3);
row_major float4x4 clipToPrevious : register(c0);
float4 frame : register(c4);   // render width, height, near, far
float4 jitterUV : register(c5);   // current and previous jitter in UV
float4 history : register(c6); // x = reset, y = real sub-pixel movement

struct Outputs {
    float4 z : COLOR0;
    float4 motion : COLOR1;
    float4 mask : COLOR2;
};
static const float2 TAP[5] = {float2(0,0), float2(-1.5,-.5), float2(.5,-1.5), float2(1.5,.5), float2(-.5,1.5)};

float3 now(float2 uv)  { return tex2Dlod(currentColor, float4(uv, 0, 0)).rgb; }
float3 then(float2 uv) { return tex2Dlod(previousColor, float4(uv, 0, 0)).rgb; }
float far3(float3 a, float3 b) { float3 d = abs(a - b); return max(d.x, max(d.y, d.z)); }
float metres(float z) {
    float n = frame.z, f = frame.w;
    return z <= 0 ? f * 2 : f / (1 + z * (f - n) / n);
}
// Relative distance error. The nearest of two samples, so that an outline may move by a part of a pixel.
float depthError(float2 uv, float want, float2 px) {
    // Or by a whole one: the picture lies a part of a pixel further every time, and an edge that stands still jumps to and fro.
    float2 at = (floor(uv / px) + .5) * px; float e = 1.e9;
    for (int k = 0; k < 9; k++) e = min(e, abs(metres(tex2Dlod(previousDepth, float4(at + (float2(k % 3, k / 3) - 1)*px, 0, 0)).r) - want));
    return e / max(want, .5);
}
float colorError(float2 oldUV, float3 c[5], float2 px) {
    float e = 0;
    for (int i = 0; i < 5; i++) e += far3(then(oldUV + TAP[i]*px), c[i]);
    return e * .2;
}
// How far a colour lies outside of everything within a pixel of the old place, read from whole pixels.
// Standing detail that was sampled a part of a pixel further stays inside; something new does not.
float outside(float2 oldUV, float3 c, float2 px) {
    float2 at = (floor(oldUV / px) + .5) * px;
    float3 lo = 1, hi = 0;
    for (int k = 0; k < 9; k++) {
        float3 s = then(at + (float2(k % 3, k / 3) - 1)*px);
        lo = min(lo, s); hi = max(hi, s);
    }
    float3 x = max(lo - c, c - hi);
    return max(0, max(x.x, max(x.y, x.z)));
}
float cost(float2 oldUV, float want, float3 c[5], float2 px) {
    float out1 = any(oldUV < px) || any(oldUV > 1 - px) ? 1 : 0;
    return colorError(oldUV, c, px) + .35*saturate(depthError(oldUV, want, px)*6 - .25) + out1;
}

Outputs main(float2 uv : TEXCOORD0) {
    Outputs o;
    o.z = float4(0, 0, 0, 0);
    o.motion = o.mask = float4(0, 0, 0, 0);
    float n = frame.z, f = frame.w;
    // With real geometry movement the image already contains the offset. Remove it only for
    // the way back to the last frame, never twice in the texture samples.
    float2 here = uv - jitterUV.xy;
    float2 sampleUV = history.y > .5 ? uv : here;
    float w = tex2Dlod(viewDistance, float4(max(sampleUV, history.zw), 0, 0)).r;
    [branch] if (!(n > 0 && f > n && w > 0)) return o;
    float biasZ = (n / (f - n)) * (1.0 - f / max(w, n));
    // Reversed: 1 near, 0 far. Counted towards 1, all distances beyond a few metres would share the
    // last digits, and FSR would take the rounding for new things and forget its picture every frame.
    o.z.x = saturate(-biasZ);
    [branch] if (history.x > .5 || w < n || any(frame.xy < 1)) return o;
    float2 ndc = here * float2(2, -2) + float2(-1, 1);
    float4 prior = mul(float4(ndc, biasZ, 1), clipToPrevious);
    [branch] if (!(prior.w > 1.e-6)) return o;
    float2 delta = (prior.xy / prior.w - ndc) * float2(.5, -.5);
    o.motion.xy = delta * frame.xy;
    [branch] if (w > f || any(abs(delta) > .5)) return o;

    float2 px = 1.0 / frame.xy;
    float2 back = here + jitterUV.zw;              // the same place in the last frame's grid
    float3 c[5];
    float3 lo = 1, hi = 0;
    for (int i = 0; i < 5; i++) { c[i] = now(sampleUV + TAP[i]*px); lo = min(lo, c[i]); hi = max(hi, c[i]); }
    // Fine detail looks different after a part of a pixel. That is no movement.
    float room = .014 + .34 * far3(hi, lo);
    float a = cost(back + delta, w*prior.w, c, px);
    // Thin standing lines come and go between the samples: one odd pixel is no movement. A thing that
    // really moves is wrong in several places at once, or stands at another distance.
    float self = outside(back + delta, c[0], px), wrong = self > .010 ? 1 : 0;
    for (int j = 1; j < 5; j++) {
        float2 t = TAP[j]*2*px;
        wrong += outside(back + delta + t, now(sampleUV + t), px) > .010 ? 1 : 0;
    }
    float off = depthError(back + delta, w*prior.w, px);
    bool moved = wrong > 1.5 || off > .04;
    bool slides = dot(delta*frame.xy, delta*frame.xy) > .04;
    [branch] if (!moved && !slides) { o.mask = o.motion.z = saturate(self*5 - .4) * .6; return o; }

    // A far wall of equal windows: one sub-pixel step in eight made the next window fit better than its own, and the wall
    // got a movement it never made (lit windows blinked). Where the distance agrees with the camera, far things stand.
    [branch] if (off <= .04 && w > 90) { o.mask = o.motion.z = saturate(self*5 - .4) * .6; return o; }
    float2 best = delta;
    float least = a * .8;                          // another answer has to be clearly better
    float2 start = 0;
    float b = cost(back, w, c, px);
    if (b < least) { best = 0; least = b; } 
    // The camera's answer fits, and standing still on the screen is not clearly better.
    [branch] if (!moved && b > a * .6) { o.mask = o.motion.z = saturate(self*5 - .4) * .6; return o; }
    [branch] if (least > room) {
        // every 4 pixels around both, then closer
        float2 around[2] = {float2(0,0), delta};
        [loop] for (int k = 0; k < 2; k++) {
            [loop] for (int q = 0; q < 24; q++) {
                int m = q < 12 ? q : q + 1;
                float2 s = (float2(m % 5, m / 5) - 2) * 4 * px + around[k];
                float e = cost(back + s, w, c, px) + .004;
                if (e < least) { least = e; best = s; }
            }
        }
    }
    [branch] if (least > room * .5) {
        float stepPx = 2;
        [loop] for (int r = 0; r < 3; r++) {
            float2 mid = best;
            [loop] for (int q = 0; q < 8; q++) {
                int m = q < 4 ? q : q + 1;
                float2 s = (float2(m % 3, m / 3) - 1) * stepPx * px + mid;
                float e = cost(back + s, w, c, px) + .001;
                if (e < least) { least = e; best = s; }
            }
            stepPx *= .5;
        }
    }
    // Accepted only when it also fits better around the pixel, or the camera's answer cannot be.
    float still5 = wrong, now5 = 0;
    for (int i2 = 0; i2 < 5; i2++) {
        float2 t = TAP[i2]*2*px;
        now5 += outside(back + best + t, now(sampleUV + t), px) > .010 ? 1 : 0;
    }
    [branch] if (off <= .04 && !(now5 < still5 - (w > 25 ? 1.5 : .5) && least < a * (w > 25 ? .5 : .7))) {
        o.motion.xy = delta * frame.xy; o.mask = o.motion.z = saturate(self*5 - .4) * .6; return o;
    }
    // Less than a part of a pixel beside the camera's own answer is the shaking of the samples, not a movement.
    [branch] if (off <= .04 && dot((best - delta)*frame.xy, (best - delta)*frame.xy) < .36) {
        o.motion.xy = delta * frame.xy; o.mask = o.motion.z = saturate(self*5 - .4) * .4; return o;
    }
    o.motion.xy = best * frame.xy;
    o.motion.w = 1;
    o.mask = saturate((min(least, a) - room) * 6) * .9;
    o.motion.z = o.mask.x;
    return o;
}
)";
// The search looks at a handful of pixels, so neighbours on one car find slightly different answers and
// its outline frays. Here they agree: every pixel near something that moves tries the answers around
// it on a larger patch of the same thing, and prefers what many of them say.
inline const char* agreeSource = R"(
sampler2D found : register(s0);          // xy = movement, w = 1 where it was searched
sampler2D currentColor : register(s1);
sampler2D previousColor : register(s2);
sampler2D distanceNow : register(s3);
float4 frame : register(c4);
float4 jitterUV : register(c5);
float4 history : register(c6);
struct Outputs { float4 motion : COLOR0; float4 mask : COLOR1; };
static const float2 NEAR[13] = {float2(0,0), float2(-1,0), float2(1,0), float2(0,-1), float2(0,1), float2(-3,-1), float2(3,1), float2(1,-3), float2(-1,3), float2(-5,4), float2(5,-4), float2(4,5), float2(-4,-5)};
static const float2 PATCH[9] = {float2(0,0), float2(-1,-1), float2(1,-1), float2(-1,1), float2(1,1), float2(-3,0), float2(3,0), float2(0,-3), float2(0,3)};
float far3(float3 a, float3 b) { float3 d = abs(a - b); return max(d.x, max(d.y, d.z)); }
float2 vec(float2 uv) { return tex2Dlod(found, float4(uv, 0, 0)).xy; }
float votes(float2 uv, float2 px, float2 v, out float2 mean) {
    float n = 0; float2 sum = 0;
    [loop] for (int m = 0; m < 13; m++) {
        float2 q = vec(uv + NEAR[m]*px), d = q - v;
        if (dot(d, d) < .3) { n += 1; sum += q; }
    }
    mean = sum / max(n, 1);
    return n / 13;
}
Outputs main(float2 uv : TEXCOORD0) {
    Outputs o;
    float2 px = 1.0 / frame.xy;
    float4 own = tex2Dlod(found, float4(uv, 0, 0));
    o.motion = float4(own.xy, 0, 0);
    o.mask = own.z;
    float searched = own.w, apart = 0;
    [loop] for (int i = 1; i < 13; i++) {
        float4 q = tex2Dlod(found, float4(uv + NEAR[i]*px, 0, 0));
        searched += q.w; apart = max(apart, dot(q.xy - own.xy, q.xy - own.xy));
    }
    // Nothing searched here, or all of them already say the same.
    [branch] if (searched < .5 || apart < .01 || history.x > .5) return o;
    float2 back = history.y > .5 ? uv - jitterUV.xy + jitterUV.zw : uv;
    float z = tex2Dlod(distanceNow, float4(uv, 0, 0)).r;
    float least = 99, error = 1; float2 best = own.xy; float3 lo = 1, hi = 0;
    [loop] for (int n = 0; n < 13; n++) {
        float2 v = vec(uv + NEAR[n]*px);
        float e = 0, all = 0;
        [loop] for (int k = 0; k < 9; k++) {
            float2 t = PATCH[k]*px;
            float q = tex2Dlod(distanceNow, float4(uv + t, 0, 0)).r;
            float w = abs(q - z) < .06*max(z, 1.e-6) ? 1 : .02;      // only the same thing counts
            float3 c = tex2Dlod(currentColor, float4(uv + t, 0, 0)).rgb;
            e += w*far3(tex2Dlod(previousColor, float4(back + v*px + t, 0, 0)).rgb, c);
            all += w;
            if (w > .5) { lo = min(lo, c); hi = max(hi, c); }
        }
        e /= all;
        float2 mean;
        float many = votes(uv, px, v, mean);
        float s = e*(1 - .35*many) - .01*many;
        if (s < least) { least = s; error = e; best = mean; }      // the average of those who agree: no steps of the search
    }
    float room = .014 + .25 * far3(hi, lo);
    o.motion.xy = best;
    o.mask = saturate((error - room) * 6) * .9;
    return o;
}
)";
// FSR needs several frames to round an edge. On things that move it has one or two, and at half the
// size their outline shows the steps of the small picture. Only there the edge is smoothed along its
// own direction (the idea of FXAA). What stands still is left exactly as FSR made it.
inline const char* edgeSource = R"(
sampler2D moving : register(s0);         // movement of the small picture
sampler2D picture : register(s1);
float4 frame : register(c0);             // render width, height, full width, height
float3 at(float2 uv) { return tex2Dlod(picture, float4(uv, 0, 0)).rgb; }
float light(float3 c) { return dot(c, float3(.299, .587, .114)); }
float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float2 px = 1 / frame.zw, small = 1 / frame.xy;
    float3 c = at(uv);
    float2 a = tex2Dlod(moving, float4(uv, 0, 0)).xy, b = a;
    for (int i = 0; i < 4; i++) {
        float2 t = float2(i < 2 ? -1 : 1, i % 2 ? -1 : 1)*1.5*small;
        float2 v = tex2Dlod(moving, float4(uv + t, 0, 0)).xy;
        a = min(a, v); b = max(b, v);
    }
    float2 most = max(abs(a), abs(b));
    float amount = saturate((max(most.x, most.y) - .03) * 12);
    [branch] if (amount <= 0) return float4(c, 1);
    float2 r = px * max(1, .62*frame.zw/frame.xy);              // as wide as the steps are
    float m = light(c), nw = light(at(uv + float2(-r.x, -r.y))), ne = light(at(uv + float2(r.x, -r.y)));
    float sw = light(at(uv + float2(-r.x, r.y))), se = light(at(uv + r));
    float lo = min(m, min(min(nw, ne), min(sw, se))), hi = max(m, max(max(nw, ne), max(sw, se)));
    [branch] if (hi - lo < max(.035, hi*.09)) return float4(c, 1);
    float2 dir = float2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    float cut = max((nw + ne + sw + se)*.03125, .0078);
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + cut), -6, 6) * px;
    float3 A = .5*(at(uv + dir*(-1./6)) + at(uv + dir*(1./6)));
    float3 B = A*.5 + .25*(at(uv - dir*.5) + at(uv + dir*.5));
    float l = light(B);
    float3 e = l < lo || l > hi ? A : B;
    return float4(lerp(c, e, amount), 1);
}
)";
} // namespace IV6Amd
