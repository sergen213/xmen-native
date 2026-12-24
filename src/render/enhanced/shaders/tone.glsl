// The game's picture holds display colours. expand() gives the scene light that the chosen tone curve would turn into such a
// colour, and compress() is the curve, so compress(expand(c)) = c: with nothing added, the game's colours stay what they are.
// Curves: 0 none (light = colour ^ 2.2), 1 ACES (Narkowicz's fit), 2 AgX (Sobotka's curve with its base look).

const mat3 kAgxIn = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051,
                         0.0784335999999992, 0.878468636469772, 0.0784336,
                         0.0792237451477643, 0.0791661274605434, 0.879142973793104);
const mat3 kAgxOut = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438,
                          -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
                          -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
const float kAgxStops = 16.5, kAgxLow = -10.0;
const vec2 kPivot = vec2(0.6060606, 0.4894596);     // middle grey: 0.18 at 10 of 16.5 stops, 0.18 ^ (1 / 2.4)
const float kSlope = 2.4, kPower = 1.5;

// Two halves of a hyperbola that meet in the pivot and pass exactly through (0, 0) and (1, 1).
float agx_scale(vec2 reach) { float t = kSlope * reach.x; return t / pow(pow(t / reach.y, kPower) - 1.0, 1.0 / kPower); }
vec3 agx_curve(vec3 x) {
    vec3 d = clamp(x, 0.0, 1.0) - kPivot.x;
    vec3 s = mix(vec3(agx_scale(kPivot)), vec3(agx_scale(1.0 - kPivot)), greaterThan(d, vec3(0.0)));
    vec3 t = kSlope * d / s;
    return s * t / pow(1.0 + pow(abs(t), vec3(kPower)), vec3(1.0 / kPower)) + kPivot.y;
}
vec3 agx_curve_back(vec3 y) {
    vec3 d = clamp(y, 0.0, 1.0) - kPivot.y;
    vec3 s = mix(vec3(agx_scale(kPivot)), vec3(agx_scale(1.0 - kPivot)), greaterThan(d, vec3(0.0)));
    vec3 u = d / s;
    return s * u / pow(max(1.0 - pow(abs(u), vec3(kPower)), 1e-6), vec3(1.0 / kPower)) / kSlope + kPivot.x;
}

vec3 expand(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    if (frame.counts.z == 2u) {
        vec3 x = agx_curve_back(kAgxIn * c);
        return kAgxOut * (0.18 * exp2(clamp(x, 0.0, 1.0) * kAgxStops + kAgxLow)); // strong colours lie outside: may be negative
    }
    vec3 y = pow(c, vec3(2.2));
    if (frame.counts.z == 0u) return y;
    vec3 a = 2.51 - 2.43 * y, b = 0.03 - 0.59 * y;      // y = x (2.51 x + 0.03) / (x (2.43 x + 0.59) + 0.14)
    return (-b + sqrt(max(b * b + 0.56 * a * y, 0.0))) / (2.0 * a);
}
vec3 compress(vec3 light) {
    if (frame.counts.z == 2u) {
        vec3 x = (log2(max(kAgxIn * light, 1e-10) / 0.18) - kAgxLow) / kAgxStops;
        return clamp(kAgxOut * agx_curve(x), 0.0, 1.0);
    }
    vec3 y = max(light, 0.0);
    if (frame.counts.z == 1u) y = y * (2.51 * y + 0.03) / (y * (2.43 * y + 0.59) + 0.14);
    return pow(clamp(y, 0.0, 1.0), vec3(1.0 / 2.2));
}
// The light of a display colour with its hue kept, for things that shine on others. Channel by channel the curves would turn a warm
// white into strong yellow.
vec3 shining(vec3 c) {
    float top = most(c);
    return top > 0.0 ? pow(c / top, vec3(2.2)) * max(expand(vec3(top)).g, 0.0) : vec3(0.0);
}
