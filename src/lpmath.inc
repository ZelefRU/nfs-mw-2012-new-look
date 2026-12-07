// ---------------------------------------------------------------- lampplace.inc's math (2.2.0-dev.409)
// The turn that puts one piece's vertices onto another's, the vertices taken in the same order (a copy of a model put
// into a big mesh keeps its vertex order): Horn's quaternion (the 4x4 matrix's largest eigenvector, Jacobi), then the
// mean distance left. a, b: n points each, already less their own centres. R: rows (b = R a).
static void LpJacobi4(double A[4][4], double V[4][4])
{
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) V[i][j] = i == j;
    for (int sweep = 0; sweep < 50; ++sweep) {
        double off = 0;
        for (int i = 0; i < 4; ++i) for (int j = i + 1; j < 4; ++j) off += A[i][j] * A[i][j];
        if (off < 1e-24) break;
        for (int p = 0; p < 4; ++p) for (int q = p + 1; q < 4; ++q) {
            if (fabs(A[p][q]) < 1e-30) continue;
            double th = (A[q][q] - A[p][p]) / (2 * A[p][q]);
            double t = (th >= 0 ? 1 : -1) / (fabs(th) + sqrt(th * th + 1));
            double c = 1 / sqrt(t * t + 1), s = t * c;
            for (int k = 0; k < 4; ++k) {   // columns p, q
                double akp = A[k][p], akq = A[k][q];
                A[k][p] = c * akp - s * akq; A[k][q] = s * akp + c * akq;
            }
            for (int k = 0; k < 4; ++k) {   // rows p, q
                double apk = A[p][k], aqk = A[q][k];
                A[p][k] = c * apk - s * aqk; A[q][k] = s * apk + c * aqk;
            }
            for (int k = 0; k < 4; ++k) {
                double vkp = V[k][p], vkq = V[k][q];
                V[k][p] = c * vkp - s * vkq; V[k][q] = s * vkp + c * vkq;
            }
        }
    }
}
// returns the root mean square distance left (m), R filled
static float LpFit(const float* a, const float* b, int n, float R[9])
{
    double S[3][3] = {};
    for (int k = 0; k < n; ++k)
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) S[i][j] += (double)a[k * 3 + i] * b[k * 3 + j];
    double N[4][4] = {
        { S[0][0] + S[1][1] + S[2][2], S[1][2] - S[2][1], S[2][0] - S[0][2], S[0][1] - S[1][0] },
        { S[1][2] - S[2][1], S[0][0] - S[1][1] - S[2][2], S[0][1] + S[1][0], S[2][0] + S[0][2] },
        { S[2][0] - S[0][2], S[0][1] + S[1][0], -S[0][0] + S[1][1] - S[2][2], S[1][2] + S[2][1] },
        { S[0][1] - S[1][0], S[2][0] + S[0][2], S[1][2] + S[2][1], -S[0][0] - S[1][1] + S[2][2] } };
    double V[4][4];
    LpJacobi4(N, V);
    int best = 0;
    for (int i = 1; i < 4; ++i) if (N[i][i] > N[best][best]) best = i;
    double w = V[0][best], x = V[1][best], y = V[2][best], z = V[3][best];
    double l = sqrt(w * w + x * x + y * y + z * z);
    if (l < 1e-12) { for (int i = 0; i < 9; ++i) R[i] = i % 4 == 0; return 1e9f; }
    w /= l; x /= l; y /= l; z /= l;
    R[0] = (float)(1 - 2 * (y * y + z * z)); R[1] = (float)(2 * (x * y - w * z)); R[2] = (float)(2 * (x * z + w * y));
    R[3] = (float)(2 * (x * y + w * z)); R[4] = (float)(1 - 2 * (x * x + z * z)); R[5] = (float)(2 * (y * z - w * x));
    R[6] = (float)(2 * (x * z - w * y)); R[7] = (float)(2 * (y * z + w * x)); R[8] = (float)(1 - 2 * (x * x + y * y));
    double e = 0;
    for (int k = 0; k < n; ++k)
        for (int i = 0; i < 3; ++i) {
            double r = R[i * 3] * a[k * 3] + R[i * 3 + 1] * a[k * 3 + 1] + R[i * 3 + 2] * a[k * 3 + 2] - b[k * 3 + i];
            e += r * r;
        }
    return (float)sqrt(e / (n > 0 ? n : 1));
}
// 2.2.0-dev.449: the same, the vertices in any order (dev.448's test: a tunnel's lamp copies in one mesh, the same
// counts, 40..68 cm off by the order: each copy's vertices listed in another order). Both pieces' main axes (their
// spread's eigenvectors); the 48 ways to lay one's axes on the other's (the axes' order and signs: also mirrored)
// each tried with every vertex to its nearest; the best refined twice (Horn on the nearest pairs). Small pieces only
// (n <= 256): nearest search n x n. R: b = R a; the error: the root mean square to the nearest
static void LpRot(const float R[9], const float* v, float* o);
static void LpEig3(const double C[3][3], double E[3][3])   // columns: the axes, largest spread first
{
    double A[4][4] = {}, V[4][4];
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) A[i][j] = C[i][j];
    A[3][3] = -1e30;   // (out of the way: smallest)
    LpJacobi4(A, V);
    int o[3] = { 0, 1, 2 };
    for (int i = 0; i < 3; ++i) for (int j = i + 1; j < 3; ++j) if (A[o[j]][o[j]] > A[o[i]][o[i]]) { int t = o[i]; o[i] = o[j]; o[j] = t; }
    for (int c = 0; c < 3; ++c) for (int r = 0; r < 3; ++r) E[r][c] = V[r][o[c]];
}
static float LpNearErr(const float* a, const float* b, int n, const float R[9], float stop2, int* pair)
{
    double e = 0, lim = (double)stop2 * n;
    for (int k = 0; k < n; ++k) {
        float q[3];
        LpRot(R, a + k * 3, q);
        float bd = 1e30f; int bi = 0;
        for (int m = 0; m < n; ++m) {
            float dx = q[0] - b[m * 3], dy = q[1] - b[m * 3 + 1], dz = q[2] - b[m * 3 + 2], d = dx * dx + dy * dy + dz * dz;
            if (d < bd) { bd = d; bi = m; }
        }
        if (pair) pair[k] = bi;
        e += bd;
        if (e > lim) return 1e9f;
    }
    return (float)sqrt(e / (n > 0 ? n : 1));
}
static float LpFitAny(const float* a, const float* b, int n, float R[9], float tol)
{
    float e0 = LpFit(a, b, n, R);   // (the same order first: the copies of a model)
    if (e0 <= tol || n > 256 || n < 3) return e0;
    double Ca[3][3] = {}, Cb[3][3] = {};
    for (int k = 0; k < n; ++k) for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) { Ca[i][j] += (double)a[k * 3 + i] * a[k * 3 + j]; Cb[i][j] += (double)b[k * 3 + i] * b[k * 3 + j]; }
    double Ea[3][3], Eb[3][3];
    LpEig3(Ca, Ea); LpEig3(Cb, Eb);
    static const int perm[6][3] = { { 0, 1, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 0, 2, 1 }, { 2, 1, 0 }, { 1, 0, 2 } };
    float best = 1e9f, BR[9];
    float stop2 = fmaxf(tol * tol * 64, 1e-6f);
    for (int p = 0; p < 6; ++p) for (int sg = 0; sg < 8; ++sg) {
        double Q[3][3] = {};
        for (int i = 0; i < 3; ++i) Q[i][perm[p][i]] = (sg >> i) & 1 ? -1 : 1;
        float Rc[9];   // R = Eb Q Ea^T
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) {
            double s = 0;
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) s += Eb[r][i] * Q[i][j] * Ea[c][j];
            Rc[r * 3 + c] = (float)s;
        }
        float e = LpNearErr(a, b, n, Rc, stop2, 0);
        if (e < best) { best = e; memcpy(BR, Rc, 36); }
    }
    if (best >= 1e8f) return e0 < best ? e0 : best;
    static float re[256 * 3];
    int pair[256];
    for (int it = 0; it < 2; ++it) {   // refined: Horn on the nearest pairs
        LpNearErr(a, b, n, BR, 1e30f, pair);
        for (int k = 0; k < n; ++k) memcpy(re + k * 3, b + pair[k] * 3, 12);
        float R2[9];
        LpFit(a, re, n, R2);
        float e2 = LpNearErr(a, b, n, R2, 1e30f, 0);
        if (e2 < best) { best = e2; memcpy(BR, R2, 36); }
    }
    memcpy(R, BR, 36);
    return best;
}
static void LpRot(const float R[9], const float* v, float* o)
{
    float t[3] = { R[0] * v[0] + R[1] * v[1] + R[2] * v[2], R[3] * v[0] + R[4] * v[1] + R[5] * v[2], R[6] * v[0] + R[7] * v[1] + R[8] * v[2] };
    o[0] = t[0]; o[1] = t[1]; o[2] = t[2];
}
// the inverse of a 3x3 (rows), false if flat
static bool LpInv3(const float X[3][3], float I[3][3])
{
    float det = X[0][0] * (X[1][1] * X[2][2] - X[1][2] * X[2][1]) - X[0][1] * (X[1][0] * X[2][2] - X[1][2] * X[2][0]) + X[0][2] * (X[1][0] * X[2][1] - X[1][1] * X[2][0]);
    if (fabsf(det) < 1e-12f) return false;
    float d = 1 / det;
    I[0][0] = (X[1][1] * X[2][2] - X[1][2] * X[2][1]) * d; I[0][1] = (X[0][2] * X[2][1] - X[0][1] * X[2][2]) * d; I[0][2] = (X[0][1] * X[1][2] - X[0][2] * X[1][1]) * d;
    I[1][0] = (X[1][2] * X[2][0] - X[1][0] * X[2][2]) * d; I[1][1] = (X[0][0] * X[2][2] - X[0][2] * X[2][0]) * d; I[1][2] = (X[0][2] * X[1][0] - X[0][0] * X[1][2]) * d;
    I[2][0] = (X[1][0] * X[2][1] - X[1][1] * X[2][0]) * d; I[2][1] = (X[0][1] * X[2][0] - X[0][0] * X[2][1]) * d; I[2][2] = (X[0][0] * X[1][1] - X[0][1] * X[1][0]) * d;
    return true;
}
