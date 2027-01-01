// VI Sling for GTA IV (ScriptHookDotNet) - GTA 6's weapons on his body (GTA 6 bundle, 2026-12-03):
//   - every long gun he carries and is not holding is slung on his back: rifles, shotguns, snipers, the LMG and the
//     launchers. The first one diagonal (barrel up over his right shoulder, the stock low by his left hip), a second one
//     crossed the other way on top of it, a third / fourth (no carry limit) upright and across the small of the back.
//     Each gun lies flat against the back (its thin side to the body), the magazine hanging down, pushed out by its own
//     width so nothing sinks into him, and further out over a bag or parachute.
//   - SMGs (Micro SMG, SMG, TBoGT's Assault SMG and Gold SMG) hang on a strap at his right thigh, muzzle down.
//   - (r1203 straps) real straps: the SMG is held by two straps round his thigh (scripts\VISling.straps +
//     update\VISling\VISling.img; Straps = 0 turns them off). (sl48) The guns on his back show no sling (BackStraps = 1
//     brings back the webbing over his shoulder and across his chest).
//   - pistols (Pistol, Combat Pistol, TLAD's Automatic 9mm, TBoGT's .44 and .50) and melee / thrown weapons stay hidden.
//   - the gun in his hands is never also on his body. Hidden in cars, boats and helicopters (they clip through the seats),
//     kept on bikes (GTA 6 shows them riding), hidden in cutscenes, while he is invisible, faded out or dead.
//   - all three episodes: every weapon is read from the game (slot, type, model), the sizes from the models themselves.
//   - the attach rotation order of ATTACH_OBJECT_TO_PED is measured once (a hidden probe in his chest, scripts\VISling.calib).
// Settings: scripts\VISling.ini (Enabled, ShowSmg, HideInCars, the placement table). Test hook: <game>\visling_test.txt.
using System;
using System.Text;
using System.IO;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using GTA;
using GTA.Native;

// ------------------------------------------------------------------ math (no game types: tested offline)
// Body frame = the ped's own axes in the bind pose: X right, Y forward, Z up (metres from the ped's origin).
// Matrices are row-major double[9]; a bone / gun frame is stored by its axes as columns.
internal static class VISlingMath
{
    public const double D2R = Math.PI / 180.0;
    public static double[] I() { return new double[] { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; }
    public static double[] Mul(double[] a, double[] b)
    {
        double[] r = new double[9];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
        return r;
    }
    public static double[] Tr(double[] a) { return new double[] { a[0], a[3], a[6], a[1], a[4], a[7], a[2], a[5], a[8] }; }
    public static double[] MulV(double[] a, double[] v) { return new double[] { a[0] * v[0] + a[1] * v[1] + a[2] * v[2], a[3] * v[0] + a[4] * v[1] + a[5] * v[2], a[6] * v[0] + a[7] * v[1] + a[8] * v[2] }; }
    public static double[] Cols(double[] x, double[] y, double[] z) { return new double[] { x[0], y[0], z[0], x[1], y[1], z[1], x[2], y[2], z[2] }; }
    public static double[] Col(double[] m, int c) { return new double[] { m[c], m[3 + c], m[6 + c] }; }
    public static double[] Add(double[] a, double[] b) { return new double[] { a[0] + b[0], a[1] + b[1], a[2] + b[2] }; }
    public static double[] Sub(double[] a, double[] b) { return new double[] { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
    public static double[] Scale(double[] a, double s) { return new double[] { a[0] * s, a[1] * s, a[2] * s }; }
    public static double Len(double[] a) { return Math.Sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
    public static double[] Norm(double[] a) { double l = Len(a); return l < 1e-9 ? new double[] { 0, 0, 0 } : Scale(a, 1.0 / l); }
    // rotation about a unit axis k by deg (right hand)
    public static double[] Axis(double[] k, double deg)
    {
        double a = deg * D2R, c = Math.Cos(a), s = Math.Sin(a), t = 1 - c, x = k[0], y = k[1], z = k[2];
        return new double[] { c + t * x * x, t * x * y - s * z, t * x * z + s * y,
                              t * x * y + s * z, c + t * y * y, t * y * z - s * x,
                              t * x * z - s * y, t * y * z + s * x, c + t * z * z };
    }
    public static double[] Basic(int axis, double rad)
    {
        double c = Math.Cos(rad), s = Math.Sin(rad);
        if (axis == 0) return new double[] { 1, 0, 0, 0, c, -s, 0, s, c };
        if (axis == 1) return new double[] { c, 0, s, 0, 1, 0, -s, 0, c };
        return new double[] { c, -s, 0, s, c, 0, 0, 0, 1 };
    }
    public static double[] RotZ(double deg) { return Basic(2, deg * D2R); }
    public static double[] QToM(double x, double y, double z, double w)
    {
        double n = Math.Sqrt(x * x + y * y + z * z + w * w); if (n < 1e-9) return I(); x /= n; y /= n; z /= n; w /= n;
        return new double[] { 1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w),
                              2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
                              2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y) };
    }
    // the angle between two rotations, degrees
    // (r1203) the angle between two bone frames once the turn about the body's vertical is taken out (the idle pose turns
    // his whole body ~37 deg: that is the pose, not another attach frame)
    public static double PoseFreeAng(double[] bind, double[] meas)
    {
        int c = Math.Abs(bind[7]) < 0.8 ? 1 : 2;      // the bone's Y axis (forward) unless it points up / down
        double[] a = Col(bind, c), b = Col(meas, c);
        double yaw = (Math.Atan2(b[1], b[0]) - Math.Atan2(a[1], a[0])) / D2R;
        return AngDeg(bind, Mul(Axis(new double[] { 0, 0, 1 }, -yaw), meas));
    }
    public static double AngDeg(double[] a, double[] b)
    {
        double[] d = Mul(Tr(a), b); double c = (d[0] + d[4] + d[8] - 1) / 2;
        double x = d[7] - d[5], y = d[2] - d[6], z = d[3] - d[1], s = Math.Sqrt(x * x + y * y + z * z) / 2;
        return Math.Atan2(s, c) / D2R;
    }
    // Euler conventions: order "ZYX" = M = Rz * Ry * Rx (each about the axes of the frame so far); sign -1 = all angles negated
    public static readonly string[] Orders = { "XYZ", "XZY", "YXZ", "YZX", "ZXY", "ZYX" };
    static int Ax(char c) { return c == 'X' ? 0 : c == 'Y' ? 1 : 2; }
    public static double[] Compose(string order, int sign, double[] r)
    {
        double[] m = I();
        for (int n = 0; n < 3; n++) { int a = Ax(order[n]); m = Mul(m, Basic(a, sign * r[a])); }
        return m;
    }
    public static double[] Decompose(string order, int sign, double[] m)
    {
        int i = Ax(order[0]), j = Ax(order[1]), k = Ax(order[2]);
        double e = (order == "XYZ" || order == "YZX" || order == "ZXY") ? 1 : -1;
        double sb = e * m[i * 3 + k]; if (sb > 1) sb = 1; if (sb < -1) sb = -1;
        double cb = Math.Sqrt(m[j * 3 + k] * m[j * 3 + k] + m[k * 3 + k] * m[k * 3 + k]);      // |cos b|, exact near the lock too
        double b = Math.Atan2(sb, cb), a, c;
        if (cb > 1e-7) { a = Math.Atan2(-e * m[j * 3 + k], m[k * 3 + k]); c = Math.Atan2(-e * m[i * 3 + j], m[i * 3 + i]); }
        else
        {   // gimbal lock (b = +-90): put it all in the first angle
            b = sb > 0 ? Math.PI / 2 : -Math.PI / 2;
            c = 0; double[] ma = Mul(m, Tr(Basic(j, b)));      // = R_i(a)
            int i1 = (i + 1) % 3, i2 = (i + 2) % 3; a = Math.Atan2(ma[i2 * 3 + i1], ma[i1 * 3 + i1]);
        }
        double[] r = new double[3]; r[i] = sign * a; r[j] = sign * b; r[k] = sign * c;
        return r;
    }

    // ---- one placement on the body
    public sealed class Place
    {
        public string name; public int bone; public double[] c = new double[3], o = new double[3];
        public double surf, tilt, roll, pitch, yaw, slide, lref; public bool stack;
        public double lean;      // (r1203 lean) deg about the axis across the gun on his back: + takes its lower end out (its top stays in)
        public double slideS = double.NaN;      // (r1203 lean) the slide of a gun shorter than lref (NaN = slide)
        public double SlideOf(double len) { return len < lref && !double.IsNaN(slideS) ? slideS : slide; }
        public Place Copy() { Place p = (Place)MemberwiseClone(); p.c = (double[])c.Clone(); p.o = (double[])o.Clone(); return p; }
    }
    // the gun's axes in the body frame. Model axes of every IV gun: +X muzzle, +Z top (sights), +Y its left side.
    // tilt / roll / pitch / yaw = 0: barrel straight up, left side against his back, top facing his left.
    //   tilt  = about the body's forward axis: + leans the barrel to his right (in the plane of his back)
    //   roll  = about the barrel (applied first)          pitch = about the body's right axis: + takes an upward barrel back
    //   yaw   = about the body's up axis, last: + turns the gun's flat side from his right towards his front
    public static double[] Orient(Place p)
    {
        double[] baseM = Cols(new double[] { 0, 0, 1 }, new double[] { 0, 1, 0 }, new double[] { -1, 0, 0 });
        double[] g = Mul(baseM, Basic(0, p.roll * D2R));
        g = Mul(Axis(new double[] { 0, 1, 0 }, p.tilt), g);
        g = Mul(Axis(new double[] { 1, 0, 0 }, p.pitch), g);
        g = Mul(Axis(new double[] { 0, 0, 1 }, p.yaw), g);
        if (p.lean != 0)      // (r1203 lean) about out x barrel: the barrel turns in, the stock end out
        {
            double[] o = Norm(p.o), x = Col(g, 0);
            double[] ax = Norm(new double[] { o[1] * x[2] - o[2] * x[1], o[2] * x[0] - o[0] * x[2], o[0] * x[1] - o[1] * x[0] });
            if (Len(ax) > 0.5) g = Mul(Axis(ax, p.lean), g);
        }
        return g;
    }
    // (r1203 profile) the box centre of a gun at a placement with no stack (Solve's, without the bone)
    public static double[] Centre(Place p, double[] mn, double[] mx, double surface, double gap)
    {
        double[] G = Orient(p); double len = mx[0] - mn[0], halfW = (mx[1] - mn[1]) / 2;
        return Add(Add(p.c, Scale(Norm(p.o), surface + gap + halfW)), Scale(Col(G, 0), p.SlideOf(len) * (len - p.lref)));
    }
    // (r1203 profile) a gun laid over another one on his back: how far the upper gun's back face (its box side towards his
    // body) must sit out from the lower gun's back face so that its real shape clears the lower gun's real shape. Upper:
    // axes Gu, box centre cu, box mnU..mxU, side map mu; lower: Gl, cl, mnL..mxL, ml. o = "out" (away from his back).
    // Each filled cell of the lower gun's side is looked up under the upper gun (+-1 cell): there the lower gun stands
    // out by h (from its back face), the upper gun's body-side surface is recessed by d (from its back face): needs h - d.
    // -1 = they do not overlap.
    public static double Under(double[] Gu, double[] cu, double[] mnU, double[] mxU, VISlingData.GunMap mu,
                               double[] Gl, double[] cl, double[] mnL, double[] mxL, VISlingData.GunMap ml, double[] o)
    {
        double[] cmU = { (mnU[0] + mxU[0]) / 2, (mnU[1] + mxU[1]) / 2, (mnU[2] + mxU[2]) / 2 };
        double[] cmL = { (mnL[0] + mxL[0]) / 2, (mnL[1] + mxL[1]) / 2, (mnL[2] + mxL[2]) / 2 };
        double[] on = Norm(o), GuT = Tr(Gu);
        bool lPlus = MulV(Tr(Gl), on)[1] > 0, uPlus = MulV(GuT, on)[1] > 0;      // +Y side out: the back face is mn[1]
        double best = -1;
        for (int ix = 0; ix < ml.nx; ix++)
            for (int iz = 0; iz < ml.nz; iz++)
            {
                int k = ix * ml.nz + iz; if (double.IsNaN(ml.lo[k])) continue;
                double h = lPlus ? ml.hi[k] - mnL[1] : mxL[1] - ml.lo[k];
                double[] l = { ml.x0 + (ix + 0.5) * ml.step, cmL[1], ml.z0 + (iz + 0.5) * ml.step };
                double[] lu = Add(MulV(GuT, Sub(Add(cl, MulV(Gl, Sub(l, cmL))), cu)), cmU);
                int jx = (int)Math.Floor((lu[0] - mu.x0) / mu.step), jz = (int)Math.Floor((lu[2] - mu.z0) / mu.step);
                for (int dx = -1; dx <= 1; dx++)
                    for (int dz = -1; dz <= 1; dz++)
                    {
                        int ux = jx + dx, uz = jz + dz; if (ux < 0 || uz < 0 || ux >= mu.nx || uz >= mu.nz) continue;
                        int c = ux * mu.nz + uz; if (double.IsNaN(mu.lo[c])) continue;
                        double d = uPlus ? mu.lo[c] - mnU[1] : mxU[1] - mu.hi[c];
                        if (h - d > best) best = h - d;
                    }
            }
        return best;
    }
    // (r1203 lean) Under's cells, one by one: for each filled cell of the lower gun under the upper one, { where along the
    // upper gun (metres from its box centre, + towards the muzzle), how far out its back face must be there (+ add) }
    public static void UnderCells(double[] Gu, double[] cu, double[] mnU, double[] mxU, VISlingData.GunMap mu,
                                  double[] Gl, double[] cl, double[] mnL, double[] mxL, VISlingData.GunMap ml, double[] o, double add, List<double[]> cells)
    {
        double[] cmU = { (mnU[0] + mxU[0]) / 2, (mnU[1] + mxU[1]) / 2, (mnU[2] + mxU[2]) / 2 };
        double[] cmL = { (mnL[0] + mxL[0]) / 2, (mnL[1] + mxL[1]) / 2, (mnL[2] + mxL[2]) / 2 };
        double[] on = Norm(o), GuT = Tr(Gu);
        bool lPlus = MulV(Tr(Gl), on)[1] > 0, uPlus = MulV(GuT, on)[1] > 0;
        for (int ix = 0; ix < ml.nx; ix++)
            for (int iz = 0; iz < ml.nz; iz++)
            {
                int k = ix * ml.nz + iz; if (double.IsNaN(ml.lo[k])) continue;
                double h = lPlus ? ml.hi[k] - mnL[1] : mxL[1] - ml.lo[k];
                double[] l = { ml.x0 + (ix + 0.5) * ml.step, cmL[1], ml.z0 + (iz + 0.5) * ml.step };
                double[] lu = Add(MulV(GuT, Sub(Add(cl, MulV(Gl, Sub(l, cmL))), cu)), cmU);
                int jx = (int)Math.Floor((lu[0] - mu.x0) / mu.step), jz = (int)Math.Floor((lu[2] - mu.z0) / mu.step);
                double need = -9;
                for (int dx = -1; dx <= 1; dx++)
                    for (int dz = -1; dz <= 1; dz++)
                    {
                        int ux = jx + dx, uz = jz + dz; if (ux < 0 || uz < 0 || ux >= mu.nx || uz >= mu.nz) continue;
                        int c = ux * mu.nz + uz; if (double.IsNaN(mu.lo[c])) continue;
                        double d = uPlus ? mu.lo[c] - mnU[1] : mxU[1] - mu.hi[c];
                        need = Math.Max(need, h - d);
                    }
                if (need > -9) cells.Add(new double[] { lu[0] - cmU[0], need + add });
            }
    }
    // (r1203 lean) the upper gun at rest, like a lever its sling pulls in at both ends: it lies on his back at two points -
    // his shoulder blade (the point of the gun at body height zTop) and his hip (zLow; a gun hanging higher: its own lower
    // end) - and over the cells (UnderCells), and tilts (up to maxLean deg) whichever way brings its middle closest to him:
    // over a stock near its lower end its bottom rides out, over a magazine near its top its top does; only what is left
    // is a parallel push. out: lean (deg, Place.lean: + = lower end out), push (its box centre outwards: Solve's stackOut)
    public static void Rest(List<double[]> cells, double[] Gu, double[] cu, double[] mn, double[] mx, double zTop, double zLow, double maxLean, out double lean, out double push)
    {
        lean = 0; push = 0;
        foreach (double[] c in cells) push = Math.Max(push, c[1]);
        if (push <= 0 || maxLean <= 0 || Gu[6] < 0.5) return;      // a gun lying flat-ish: no top and bottom on his back
        double cmx = (mn[0] + mx[0]) / 2, lo = mn[0] - cmx, hi = mx[0] - cmx;
        double aT = Math.Max(lo, Math.Min(hi, (zTop - cu[2]) / Gu[6])), aB = Math.Max(lo, Math.Min(hi, (zLow - cu[2]) / Gu[6]));
        if (aT - aB < 0.1) { aT = hi; aB = lo; }
        double x0 = -Math.Tan(maxLean * D2R), x1 = -x0;      // the slope: how much further out per metre towards the muzzle
        for (int it = 0; it < 60; it++)      // the centre's offset is convex in the slope
        {
            double m1 = x0 + (x1 - x0) / 3, m2 = x1 - (x1 - x0) / 3;
            if (RestAt(cells, aT, aB, m1) <= RestAt(cells, aT, aB, m2)) x1 = m2; else x0 = m1;
        }
        double b = (x0 + x1) / 2, a = RestAt(cells, aT, aB, b);
        if (a < push - 0.001) { push = Math.Max(0, a); lean = -Math.Atan(b) / D2R; }
    }
    static double RestAt(List<double[]> cells, double aT, double aB, double b)
    {
        double a = Math.Max(-b * aT, -b * aB);      // on his back at both points
        foreach (double[] c in cells) a = Math.Max(a, c[1] - b * c[0]);      // over the gun under it
        return a + 1e-4 * Math.Abs(b);      // the least tilt of equals
    }
    // where the gun goes: the box centre ctr (body frame), the local offset / rotation for ATTACH_OBJECT_TO_PED.
    // offMode 0 = offsets in the bone's frame, 1 = in the ped's frame, 2 = in the object's own (rotated) frame.
    public static void Solve(Place p, double[] bonePos, double[] boneR, double[] mn, double[] mx, double surface, double stackOut,
                             double gap, int offMode, out double[] off, out double[] L, out double[] G, out double[] ctr)
    {
        G = Orient(p);
        double[] cm = { (mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, (mn[2] + mx[2]) / 2 };
        double len = mx[0] - mn[0], halfW = (mx[1] - mn[1]) / 2;
        double push = surface + gap + stackOut + halfW;
        ctr = Add(Add(p.c, Scale(Norm(p.o), push)), Scale(Col(G, 0), p.SlideOf(len) * (len - p.lref)));
        double[] origin = Sub(ctr, MulV(G, cm));
        double[] d = Sub(origin, bonePos);
        L = Mul(Tr(boneR), G);
        off = MulV(Tr(boneR), d);
        if (offMode == 1) off = d;
        else if (offMode == 2) off = MulV(Tr(L), off);
    }
}

// ------------------------------------------------------------------ data (no game types: tested offline)
internal static class VISlingData
{
    // placements: Back1..Back4 (the long guns, stacked outwards in this order), Smg. Columns (ini):
    //   bone, centre right / forward / up (body frame, metres from his origin in the bind pose), out direction x y z,
    //   surface (the body's distance along "out" from the centre; -1 = his back: outfit table / BackSurface + bags),
    //   tilt, roll, pitch, yaw (degrees), slide (a gun longer than lref moves its centre by slide x the extra length along
    //   the barrel: - = down towards the stock), lref, stack (1 = stacks outwards on the guns under it)
    public static readonly string[] PlaceNames = { "Back1", "Back2", "Back3", "Back4", "Smg" };
    public static readonly string[] PlaceDefaults = {
        "13985, 0.107, 0, 0.0725,  0, -1, 0,  -1,     174,   0,  0,   0,  0.5, 0.9,  1,  0.5",      // (r1203 hang) off his right shoulder, muzzle down (GTA 6)
        "13985, -0.147, 0, 0.0725, 0, -1, 0,  -1,     186,   0,  0,   0,  0.5, 0.9,  1,  0.5",      // (r1203 hang) off his left shoulder, muzzle down
        "13985, -0.095, 0, 0.340, 0, -1, 0,  -1,     -30, 180,  0,   0,  0.5, 0.9,  1,  0",      // (r1203 V) the mirror diagonal over both
        "1203,  0, 0, 0.02,      0, -1, 0,  -1,      90,   0,  0,   0,  0,   0.9,  1",
        "423, 0.1285, 0.005, -0.33, 0.94, -0.34, 0, 0.09, 180, 90, -8, -20, 0.35, 0.3, 0" };
    // the player's bind-pose bones (player_skel.json, forward kinematics): position + axes (columns X Y Z) in the body frame
    public sealed class BoneBind { public double[] p, r; public BoneBind(double px, double py, double pz, double[] cols) { p = new double[] { px, py, pz }; r = VISlingMath.Cols(new double[] { cols[0], cols[1], cols[2] }, new double[] { cols[3], cols[4], cols[5] }, new double[] { cols[6], cols[7], cols[8] }); } }
    public static readonly Dictionary<int, BoneBind> Bind = new Dictionary<int, BoneBind>();
    static VISlingData()
    {
        Bind[417] = new BoneBind(0, 0.0227, -0.0599, new double[] { 0, 0, 1, 0, 1, 0, -1, 0, 0 });                                  // pelvis
        Bind[1202] = new BoneBind(0, -0.0206, 0.0124, new double[] { 0, 0, 1, 0, 1, 0, -1, 0, 0 });                                 // spine
        Bind[1203] = new BoneBind(0, -0.0206, 0.0828, new double[] { 0, -0.0832, 0.9965, 0, 0.9965, 0.0832, -1, 0, 0 });           // spine1
        Bind[13984] = new BoneBind(0, -0.0271, 0.1594, new double[] { 0, 0.0411, 0.9992, 0, 0.9992, -0.0411, -1, 0, 0 });          // spine2
        Bind[13985] = new BoneBind(0, -0.0225, 0.2759, new double[] { 0, 0.1329, 0.9911, 0, 0.9911, -0.1329, -1, 0, 0 });          // spine3
        Bind[1204] = new BoneBind(0, 0.0096, 0.5166, new double[] { 0, 0.2550, 0.9670, 0.0001, 0.9670, -0.2550, -1, 0.0001, 0 });  // neck
        Bind[418] = new BoneBind(-0.1285, 0.0227, -0.0599, new double[] { -0.0296, -0.0010, -0.9996, 0.0252, 0.9997, -0.0017, 0.9992, -0.0253, -0.0296 });  // left thigh
        Bind[423] = new BoneBind(0.1285, 0.0227, -0.0599, new double[] { 0.0296, -0.0010, -0.9996, -0.0253, 0.9997, -0.0017, 0.9992, 0.0253, 0.0296 });    // right thigh
    }

    // the guns' own sizes (vertex bounds of the game's models, LOD 0; +X muzzle, +Y left side, +Z top). ep -1 = any.
    public sealed class Dims { public int ep; public double[] mn, mx; }
    public static readonly Dictionary<string, List<Dims>> GunDims = new Dictionary<string, List<Dims>>();
    static void D(string n, int ep, double a, double b, double c, double d, double e, double f)
    {
        List<Dims> l; if (!GunDims.TryGetValue(n, out l)) { l = new List<Dims>(); GunDims[n] = l; }
        Dims x = new Dims(); x.ep = ep; x.mn = new double[] { a, b, c }; x.mx = new double[] { d, e, f }; l.Add(x);
    }
    public static void InitDims()
    {
        if (GunDims.Count > 0) return;
        D("rpg", -1, -0.658, -0.046, -0.072, 0.307, 0.084, 0.181);
        D("w_ak47", -1, -0.512, -0.028, -0.123, 0.396, 0.007, 0.151);
        D("w_m4", -1, -0.456, -0.052, -0.065, 0.436, 0.022, 0.174);
        D("w_mp5", -1, 0.016, -0.023, -0.094, 0.447, 0.037, 0.149);
        D("w_psg1", -1, -0.462, -0.020, -0.091, 0.607, 0.033, 0.149);
        D("w_pumpshot", 1, -0.280, -0.020, -0.084, 0.659, 0.020, 0.083);      // TLAD's own copy
        D("w_pumpshot", -1, -0.329, -0.020, -0.074, 0.659, 0.019, 0.078);
        D("w_rifle", -1, -0.565, -0.038, -0.084, 0.512, 0.028, 0.167);
        D("w_shotgun", -1, -0.375, -0.022, -0.087, 0.185, 0.016, 0.076);
        D("w_uzi", -1, -0.134, -0.020, -0.183, 0.096, 0.020, 0.101);
        D("w_e1_glauncher", -1, -0.272, -0.027, -0.093, 0.318, 0.027, 0.093);
        D("w_e1_sawnoff", -1, -0.022, 0.003, -0.056, 0.514, 0.062, 0.086);
        D("w_e1_sweeper", -1, 0.036, -0.054, -0.057, 0.519, 0.079, 0.115);
        D("w_e2_aa12", -1, -0.330, -0.090, -0.136, 0.566, 0.090, 0.201);
        D("w_e2_aa12_exp", -1, -0.330, -0.090, -0.136, 0.566, 0.090, 0.201);
        D("w_e2_dsr1", -1, -0.516, -0.053, -0.074, 0.457, 0.036, 0.207);
        D("w_e2_glauncher", -1, -0.272, -0.027, -0.093, 0.318, 0.027, 0.093);
        D("w_e2_m249", -1, -0.349, -0.095, -0.145, 0.681, 0.095, 0.113);
        D("w_e2_p90", -1, -0.232, -0.022, -0.084, 0.445, 0.023, 0.135);
        D("w_e2_uzi", -1, -0.201, -0.025, -0.174, 0.269, 0.029, 0.115);
    }
    // (r1203 relief) how much closer than its box each gun can sit on his back, per back placement (Back1..Back4), metres:
    // the minimum over every outfit of the episodes (bind-pose meshes) and both GTA 6 Niko bodies - scratchpad relief.py.
    // ep -1 = any episode's copy of the model.
    public static readonly Dictionary<string, double[]> Relief = new Dictionary<string, double[]>();
    static void R(string n, int ep, double a, double b, double c, double d) { Relief[n + "|" + ep] = new double[] { a, b, c, d }; }
    public static void InitRelief()
    {
        if (Relief.Count > 0) return;
        R("rpg", -1, -0.004, 0.022, -0.004, 0.007);
        R("w_ak47", -1, -0.028, -0.025, -0.011, -0.029);
        R("w_e1_glauncher", -1, 0.017, 0.024, 0.018, 0.017);
        R("w_e1_sawnoff", -1, 0.031, 0.024, 0.028, 0.014);
        R("w_e1_sweeper", -1, 0.017, 0.035, 0.021, 0.019);
        R("w_e2_aa12", -1, -0.027, -0.004, 0.011, -0.029);
        R("w_e2_aa12_exp", -1, -0.027, -0.004, 0.011, -0.029);
        R("w_e2_dsr1", -1, -0.015, -0.020, -0.011, -0.018);
        R("w_e2_glauncher", -1, -0.010, -0.000, -0.014, -0.025);
        R("w_e2_m249", -1, -0.031, -0.009, 0.007, -0.026);
        R("w_m4", -1, -0.010, -0.007, 0.002, -0.022);
        R("w_psg1", -1, -0.036, -0.019, -0.022, -0.025);
        R("w_pumpshot", -1, -0.017, -0.001, -0.018, -0.017);
        R("w_pumpshot", 1, 0.021, 0.024, 0.013, 0.017);
        R("w_rifle", -1, -0.038, -0.017, -0.011, -0.024);
        R("w_shotgun", -1, -0.006, -0.002, -0.014, -0.016);
    }
    // (r1203 fit) per episode / model / back place: its pitch and its relief on each uppr drawable (sling\fit_v.py)
    public static readonly Dictionary<string, double[]> Fit = new Dictionary<string, double[]>();
    static void P(string n, int ep, int place, double pitch, params double[] rel) { double[] v = new double[rel.Length + 1]; v[0] = pitch; Array.Copy(rel, 0, v, 1, rel.Length); Fit[n + "|" + ep + "|" + place] = v; }
    public static void InitFit()
    {
        if (Fit.Count > 0) return;
        P("rpg", 0, 0, 6, 0.070, 0.058, 0.062, 0.074, 0.068, 0.059, 0.048, 0.050, 0.058, 0.065, 0.064, 0.048, 0.054, 0.043, 0.054, 0.056, 0.069, 0.054);
        P("rpg", 0, 1, 4, 0.054, 0.073, 0.068, 0.077, 0.056, 0.078, 0.058, 0.071, 0.069, 0.056, 0.056, 0.064, 0.074, 0.062, 0.065, 0.063, 0.057, 0.057);
        P("rpg", 0, 2, 4, 0.034, 0.047, 0.047, 0.049, 0.039, 0.056, 0.036, 0.051, 0.044, 0.041, 0.032, 0.043, 0.051, 0.042, 0.038, 0.046, 0.035, 0.036);      // (heavy2)
        P("rpg", 0, 3, 6, 0.063, 0.073, 0.060, 0.072, 0.061, 0.082, 0.065, 0.076, 0.061, 0.059, 0.066, 0.071, 0.078, 0.070, 0.055, 0.062, 0.063, 0.065);
        P("w_ak47", 0, 0, 5, 0.028, 0.031, 0.018, 0.031, 0.024, 0.038, 0.020, 0.029, 0.019, 0.022, 0.025, 0.030, 0.033, 0.027, 0.022, 0.019, 0.023, 0.027);
        P("w_ak47", 0, 1, 6, 0.024, 0.029, 0.015, 0.029, 0.020, 0.027, 0.017, 0.025, 0.018, 0.022, 0.021, 0.022, 0.026, 0.018, 0.019, 0.014, 0.023, 0.026);
        P("w_ak47", 0, 2, 0, 0.002, 0.007, 0.015, 0.019, 0.005, 0.027, 0.000, 0.022, 0.009, 0.014, 0.001, 0.011, 0.022, 0.009, 0.013, 0.007, -0.003, -0.000);
        P("w_ak47", 0, 3, 6, 0.031, 0.036, 0.022, 0.034, 0.028, 0.038, 0.024, 0.030, 0.022, 0.026, 0.034, 0.028, 0.033, 0.025, 0.026, 0.022, 0.029, 0.032);
        P("w_m4", 0, 0, 2, 0.032, 0.036, 0.042, 0.042, 0.037, 0.057, 0.034, 0.045, 0.036, 0.039, 0.027, 0.038, 0.053, 0.039, 0.030, 0.041, 0.028, 0.031);
        P("w_m4", 0, 1, 5, 0.025, 0.036, 0.026, 0.038, 0.031, 0.047, 0.025, 0.045, 0.029, 0.033, 0.022, 0.033, 0.043, 0.034, 0.026, 0.022, 0.025, 0.027);
        P("w_m4", 0, 2, 2, 0.013, 0.020, 0.025, 0.023, 0.017, 0.042, 0.016, 0.029, 0.020, 0.021, 0.013, 0.019, 0.037, 0.020, 0.017, 0.023, 0.012, 0.014);
        P("w_m4", 0, 3, 6, 0.032, 0.043, 0.031, 0.044, 0.039, 0.055, 0.039, 0.047, 0.036, 0.037, 0.041, 0.046, 0.050, 0.039, 0.030, 0.037, 0.035, 0.034);
        P("w_psg1", 0, 0, 6, 0.033, 0.039, 0.041, 0.042, 0.038, 0.056, 0.040, 0.053, 0.033, 0.042, 0.028, 0.041, 0.051, 0.043, 0.032, 0.034, 0.031, 0.032);
        P("w_psg1", 0, 1, 6, 0.028, 0.034, 0.018, 0.033, 0.023, 0.042, 0.021, 0.035, 0.025, 0.027, 0.026, 0.033, 0.037, 0.031, 0.021, 0.026, 0.026, 0.030);
        P("w_psg1", 0, 2, -4, 0.000, 0.009, 0.016, 0.021, 0.001, 0.029, 0.001, 0.018, 0.011, 0.010, 0.003, 0.009, 0.024, 0.007, 0.011, 0.008, -0.001, 0.001);
        P("w_psg1", 0, 3, 6, 0.034, 0.042, 0.028, 0.042, 0.029, 0.049, 0.028, 0.045, 0.031, 0.026, 0.032, 0.040, 0.045, 0.034, 0.025, 0.029, 0.030, 0.036);
        P("w_pumpshot", 0, 0, 6, 0.038, 0.040, 0.047, 0.044, 0.037, 0.062, 0.042, 0.048, 0.040, 0.043, 0.034, 0.040, 0.055, 0.040, 0.041, 0.040, 0.033, 0.036);
        P("w_pumpshot", 0, 1, 6, 0.038, 0.044, 0.030, 0.043, 0.034, 0.050, 0.030, 0.050, 0.034, 0.041, 0.035, 0.046, 0.046, 0.044, 0.031, 0.027, 0.037, 0.037);
        P("w_pumpshot", 0, 2, -7, -0.004, 0.011, 0.008, 0.020, 0.001, 0.025, 0.000, 0.015, 0.012, 0.004, 0.000, 0.006, 0.020, 0.004, 0.006, 0.008, -0.003, -0.002);
        P("w_pumpshot", 0, 3, 3, 0.033, 0.045, 0.032, 0.044, 0.031, 0.056, 0.035, 0.048, 0.035, 0.031, 0.038, 0.044, 0.052, 0.037, 0.029, 0.040, 0.035, 0.035);
        P("w_rifle", 0, 0, 6, 0.036, 0.041, 0.035, 0.044, 0.034, 0.050, 0.035, 0.046, 0.032, 0.039, 0.032, 0.040, 0.044, 0.039, 0.030, 0.033, 0.033, 0.036);
        P("w_rifle", 0, 1, 6, 0.038, 0.031, 0.035, 0.042, 0.028, 0.034, 0.028, 0.034, 0.032, 0.041, 0.038, 0.027, 0.031, 0.024, 0.030, 0.022, 0.036, 0.037);
        P("w_rifle", 0, 2, -8, 0.008, 0.019, 0.021, 0.032, 0.014, 0.037, 0.012, 0.027, 0.022, 0.016, 0.013, 0.018, 0.032, 0.016, 0.019, 0.018, 0.009, 0.010);
        P("w_rifle", 0, 3, 2, 0.033, 0.042, 0.029, 0.043, 0.030, 0.052, 0.032, 0.045, 0.033, 0.031, 0.038, 0.040, 0.048, 0.032, 0.028, 0.031, 0.034, 0.034);
        P("w_shotgun", 0, 0, 3, 0.020, 0.033, 0.034, 0.033, 0.021, 0.045, 0.026, 0.037, 0.034, 0.023, 0.015, 0.026, 0.040, 0.025, 0.023, 0.039, 0.018, 0.018);
        P("w_shotgun", 0, 1, 2, 0.008, 0.021, 0.020, 0.028, 0.013, 0.036, 0.012, 0.024, 0.020, 0.016, 0.009, 0.017, 0.031, 0.015, 0.019, 0.018, 0.009, 0.010);
        P("w_shotgun", 0, 2, 0, -0.001, 0.007, 0.011, 0.015, 0.005, 0.027, 0.000, 0.016, 0.007, 0.008, 0.000, 0.008, 0.022, 0.007, 0.011, 0.007, -0.003, 0.000);
        P("w_shotgun", 0, 3, 6, 0.034, 0.044, 0.031, 0.041, 0.028, 0.053, 0.034, 0.051, 0.032, 0.031, 0.034, 0.043, 0.048, 0.041, 0.028, 0.034, 0.033, 0.036);
        P("rpg", 1, 0, 0, 0.060);
        P("rpg", 1, 1, -1, 0.059);
        P("rpg", 1, 2, -4, 0.048);      // (heavy2)
        P("rpg", 1, 3, 6, 0.047);
        P("w_ak47", 1, 0, -1, 0.014);
        P("w_ak47", 1, 1, -1, 0.016);
        P("w_ak47", 1, 2, -8, 0.024);
        P("w_ak47", 1, 3, 3, 0.014);
        P("w_e1_glauncher", 1, 0, -10, -0.023);
        P("w_e1_glauncher", 1, 1, -10, -0.015);
        P("w_e1_glauncher", 1, 2, -8, 0.025);
        P("w_e1_glauncher", 1, 3, 2, 0.018);
        P("w_e1_sawnoff", 1, 0, -8, -0.004);
        P("w_e1_sawnoff", 1, 1, -10, -0.012);
        P("w_e1_sawnoff", 1, 2, -8, 0.030);
        P("w_e1_sawnoff", 1, 3, 6, 0.020);
        P("w_e1_sweeper", 1, 0, -10, -0.029);
        P("w_e1_sweeper", 1, 1, -5, 0.011);
        P("w_e1_sweeper", 1, 2, -8, 0.033);
        P("w_e1_sweeper", 1, 3, -8, 0.021);
        P("w_m4", 1, 0, -2, 0.026);
        P("w_m4", 1, 1, 0, 0.024);
        P("w_m4", 1, 2, -8, 0.032);
        P("w_m4", 1, 3, 6, 0.018);
        P("w_psg1", 1, 0, 2, 0.026);
        P("w_psg1", 1, 1, -1, 0.020);
        P("w_psg1", 1, 2, -8, 0.021);
        P("w_psg1", 1, 3, 6, 0.016);
        P("w_pumpshot", 1, 0, 5, 0.036);
        P("w_pumpshot", 1, 1, 2, 0.030);
        P("w_pumpshot", 1, 2, -8, 0.029);
        P("w_pumpshot", 1, 3, 6, 0.020);
        P("w_rifle", 1, 0, 0, 0.023);
        P("w_rifle", 1, 1, -5, 0.019);
        P("w_rifle", 1, 2, -8, 0.036);
        P("w_rifle", 1, 3, 6, 0.020);
        P("w_shotgun", 1, 0, -5, -0.001);
        P("w_shotgun", 1, 1, -5, 0.005);
        P("w_shotgun", 1, 2, -8, 0.024);
        P("w_shotgun", 1, 3, 6, 0.018);
        P("rpg", 2, 0, -3, 0.029, 0.017, 0.009, 0.017, 0.005);
        P("rpg", 2, 1, -2, 0.028, 0.016, 0.008, 0.023, 0.020);
        P("rpg", 2, 2, -7, 0.026, 0.013, 0.015, 0.034, 0.032);      // (heavy2)
        P("rpg", 2, 3, 5, 0.014, 0.020, -0.001, 0.007, 0.001);
        P("w_ak47", 2, 0, -6, -0.018, -0.030, -0.031, -0.022, -0.019);
        P("w_ak47", 2, 1, -6, -0.018, -0.030, -0.032, -0.016, -0.020);
        P("w_ak47", 2, 2, -4, 0.009, 0.004, 0.002, 0.012, 0.015);
        P("w_ak47", 2, 3, 5, -0.017, -0.017, -0.037, -0.032, -0.041);
        P("w_e2_aa12", 2, 0, -10, -0.023, -0.008, -0.009, -0.022, -0.014);
        P("w_e2_aa12", 2, 1, -10, 0.019, -0.008, -0.006, 0.008, 0.000);
        P("w_e2_aa12", 2, 2, -8, 0.033, 0.017, 0.018, 0.033, 0.040);
        P("w_e2_aa12", 2, 3, -8, 0.001, 0.001, -0.014, -0.018, -0.018);
        P("w_e2_aa12_exp", 2, 0, -10, -0.023, -0.008, -0.009, -0.022, -0.014);
        P("w_e2_aa12_exp", 2, 1, -10, 0.019, -0.008, -0.006, 0.008, 0.000);
        P("w_e2_aa12_exp", 2, 2, -8, 0.033, 0.017, 0.018, 0.033, 0.040);
        P("w_e2_aa12_exp", 2, 3, -8, 0.001, 0.001, -0.014, -0.018, -0.018);
        P("w_e2_dsr1", 2, 0, -5, -0.006, -0.018, -0.017, -0.011, -0.006);
        P("w_e2_dsr1", 2, 1, -5, -0.005, -0.017, -0.018, -0.008, -0.007);
        P("w_e2_dsr1", 2, 2, -8, 0.011, 0.020, 0.018, 0.039, 0.029);
        P("w_e2_dsr1", 2, 3, 4, -0.005, -0.002, -0.017, -0.019, -0.020);
        P("w_e2_glauncher", 2, 0, -10, -0.029, -0.043, -0.048, -0.034, -0.038);
        P("w_e2_glauncher", 2, 1, -9, -0.024, -0.037, -0.042, -0.017, -0.030);
        P("w_e2_glauncher", 2, 2, -8, 0.012, -0.001, -0.002, 0.031, 0.011);
        P("w_e2_glauncher", 2, 3, 6, -0.013, -0.003, -0.016, -0.026, -0.018);
        P("w_e2_m249", 2, 0, -10, -0.023, -0.008, -0.011, -0.023, -0.015);
        P("w_e2_m249", 2, 1, -10, 0.013, -0.013, -0.011, 0.006, -0.001);
        P("w_e2_m249", 2, 2, -7, 0.027, 0.010, 0.012, 0.032, 0.024);
        P("w_e2_m249", 2, 3, -7, -0.013, -0.005, -0.018, -0.025, -0.020);
        P("w_m4", 2, 0, -7, -0.007, -0.022, -0.020, -0.014, -0.008);
        P("w_m4", 2, 1, -7, -0.010, -0.021, -0.023, -0.001, -0.012);
        P("w_m4", 2, 2, -8, 0.017, 0.004, 0.003, 0.037, 0.015);
        P("w_m4", 2, 3, 6, -0.016, -0.003, -0.017, -0.014, -0.019);
        P("w_psg1", 2, 0, -4, -0.005, -0.018, -0.016, -0.009, -0.006);
        P("w_psg1", 2, 1, -5, -0.008, -0.018, -0.019, -0.012, -0.007);
        P("w_psg1", 2, 2, -5, 0.010, -0.001, -0.002, 0.006, 0.008);
        P("w_psg1", 2, 3, 6, -0.017, -0.003, -0.012, -0.023, -0.016);
        P("w_pumpshot", 2, 0, -4, -0.001, -0.014, -0.014, -0.001, -0.003);
        P("w_pumpshot", 2, 1, -5, -0.005, -0.018, -0.019, 0.006, -0.007);
        P("w_pumpshot", 2, 2, -7, 0.010, -0.001, -0.002, 0.022, 0.012);
        P("w_pumpshot", 2, 3, 6, -0.013, 0.001, -0.007, -0.014, -0.012);
        P("w_rifle", 2, 0, -5, -0.009, -0.020, -0.019, -0.008, -0.009);
        P("w_rifle", 2, 1, -6, -0.006, -0.020, -0.020, 0.007, -0.006);
        P("w_rifle", 2, 2, -8, 0.021, 0.011, 0.010, 0.036, 0.023);
        P("w_rifle", 2, 3, 6, -0.013, 0.001, -0.014, -0.024, -0.018);
        P("w_shotgun", 2, 0, -3, -0.001, -0.015, -0.014, -0.003, -0.000);
        P("w_shotgun", 2, 1, -3, -0.003, -0.015, -0.015, 0.003, -0.005);
        P("w_shotgun", 2, 2, -8, 0.009, -0.004, -0.004, 0.032, 0.010);
        P("w_shotgun", 2, 3, 6, -0.013, -0.003, -0.006, -0.011, -0.010);
    }
    public static double PitchOf(string model, int ep, int place) { InitFit(); double[] v; return model != null && Fit.TryGetValue(model + "|" + ep + "|" + place, out v) ? v[0] : 0; }
    public static double ReliefOf(string model, int ep, int place, int uppr)
    {
        InitFit(); double[] v;
        if (model != null && uppr >= 0 && Fit.TryGetValue(model + "|" + ep + "|" + place, out v) && uppr + 1 < v.Length) return v[uppr + 1];
        return ReliefOf(model, ep, place);
    }
    public static double ReliefOf(string model, int ep, int place)
    {
        InitRelief(); double[] r;
        if (place < 0 || place > 3 || model == null) return 0;
        if (Relief.TryGetValue(model + "|" + ep, out r) || Relief.TryGetValue(model + "|-1", out r)) return r[place];      // (r1203 V) < 0 = out
        return 0;
    }
    // (r1203 profile) each gun's two side surfaces, every 2 cm over its side (X along, Z up): the lowest / highest Y there
    // (NaN = empty). scripts\VISling.guns, made by gta6_bundle\sling\gun_profile.py from the game's LOD 0 models.
    public sealed class GunMap { public double x0, z0, step, bore; public int nx, nz; public double[] lo, hi; }      // bore: its muzzle's height (local Z)
    public static readonly Dictionary<string, GunMap> Maps = new Dictionary<string, GunMap>();
    public static string LoadMaps(string[] lines)
    {
        Maps.Clear(); int n = 0;
        foreach (string raw in lines)
        {
            string t = raw.Trim(); if (!t.StartsWith("gun ")) continue;
            string[] a = t.Split(new char[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            GunMap m = new GunMap(); System.Globalization.CultureInfo ci = System.Globalization.CultureInfo.InvariantCulture;
            m.x0 = double.Parse(a[3], ci); m.z0 = double.Parse(a[4], ci); m.step = double.Parse(a[5], ci);
            m.nx = int.Parse(a[6], ci); m.nz = int.Parse(a[7], ci); int c = m.nx * m.nz;
            if (a.Length < 8 + 2 * c) continue;
            m.lo = new double[c]; m.hi = new double[c];
            for (int i = 0; i < c; i++)
            {
                m.lo[i] = a[8 + i] == "-" ? double.NaN : double.Parse(a[8 + i], ci);
                m.hi[i] = a[8 + c + i] == "-" ? double.NaN : double.Parse(a[8 + c + i], ci);
            }
            double bz = 0; int bn = 0;      // the bore line's height: the muzzle end's cells (the last two filled columns)
            for (int ix = m.nx - 1, cols = 0; ix >= 0 && cols < 2; ix--)
            {
                bool any = false;
                for (int iz = 0; iz < m.nz; iz++) if (!double.IsNaN(m.lo[ix * m.nz + iz])) { bz += m.z0 + (iz + 0.5) * m.step; bn++; any = true; }
                if (any) cols++;
            }
            m.bore = bn > 0 ? bz / bn : m.z0 + m.nz * m.step / 2;
            Maps[a[1] + "|" + a[2]] = m; n++;
        }
        return n + " gun maps";
    }
    public static GunMap MapOf(string model, int ep)
    {
        GunMap m; if (model == null) return null;
        if (Maps.TryGetValue(model + "|" + ep, out m) || Maps.TryGetValue(model + "|-1", out m)) return m;
        return null;
    }
    // his back per outfit (UPPR drawable; furthest point behind the origin, z -0.2..0.5, playerped.rpf of each episode)
    public static readonly double[][] UpprBack = {
        new double[] { 0.161, 0.170, 0.162, 0.177, 0.140, 0.171, 0.138, 0.164, 0.165, 0.164, 0.156, 0.154, 0.166, 0.156, 0.171, 0.146, 0.153, 0.159 },
        new double[] { 0.180 },
        new double[] { 0.160, 0.138, 0.143, 0.171, 0.149 } };
    // bags / packs (component 3 SUSE, 8 SUS2): episode, component, drawable, back, the weapon it needs (0 = none).
    // (r1203 chute) TBoGT's SUS2 1 / 2 is the parachute rig: Luis keeps the drawable all the time, the episode hides it
    // (not drawn on foot nor in freefall with the parachute carried, sl8 / sl9) - counted only with the parachute (41) in
    // his hand. Counted always, the guns hung 9-27 cm off his jacket (sl4).
    public static readonly double[,] BagBack = { { 0, 3, 1, 0.360, 0 }, { 0, 3, 2, 0.183, 0 }, { 0, 3, 3, 0.320, 0 }, { 2, 3, 2, 0.360, 0 }, { 2, 8, 1, 0.246, 41 }, { 2, 8, 2, 0.244, 41 } };

    // one ini line of a placement (15 numbers), throws when it is not one
    public static VISlingMath.Place ParsePlace(string name, string s)
    {
        string[] a = s.Split(new char[] { ',', ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
        if (a.Length < 15) throw new Exception(a.Length + " numbers, 15 wanted");
        double[] n = new double[15];
        for (int i = 0; i < 15; i++) n[i] = double.Parse(a[i], NumberStyles.Float, CultureInfo.InvariantCulture);
        VISlingMath.Place p = new VISlingMath.Place(); p.name = name; p.bone = (int)n[0];
        p.c = new double[] { n[1], n[2], n[3] }; p.o = new double[] { n[4], n[5], n[6] }; p.surf = n[7];
        p.tilt = n[8]; p.roll = n[9]; p.pitch = n[10]; p.yaw = n[11]; p.slide = n[12]; p.lref = n[13]; p.stack = n[14] != 0;
        if (a.Length > 15) p.slideS = double.Parse(a[15], NumberStyles.Float, CultureInfo.InvariantCulture);      // (r1203 lean)
        return p;
    }
}

// ------------------------------------------------------------------ straps (r1203): webbing laid along each gun's sling (no game types: tested offline)
// The user: "add a real weapon strap and stuff for those gun so they dont just fly and are actually being held by something".
// Back guns: a two-point sling - from the front swivel over the shoulder, tight across the chest, round the opposite hip and
// back to the swivel at the stock: the outfit's outline in the gun's plane (gta6_bundle\sling\strap_loops.py ->
// scripts\VISling.straps), the stretch the gun lies on cut out. SMG: a leg rig, two straps round the thigh and over the gun.
// One strap piece = CJ_R_ICON_FLAG (the MP race flag; MPBackground's gta_emissive never drew, sl11) replaced by a 6 cm length of black webbing (sling\strap_model.py ->
// update\VISling\VISling.img), its axes X along the strap, Y out from the body, Z across.
internal static class VISlingStrap
{
    public const double Spacing = 0.042, Out = 0.0046;      // a piece every 4.2 cm (they overlap); half the webbing + 3 mm off the cloth
    public const double FrontSwivel = 0.72, RearSwivel = 0.08;      // along the gun's length from the stock end
    public const double HangLift = 0.70;      // (r1203 hang) a hung gun's top strap rises at least 35 deg to the shoulder
    public static readonly Dictionary<string, double[][]> Back = new Dictionary<string, double[][]>();      // "ep|uppr|R" (Back1) / "L" (Back2)
    public static readonly Dictionary<string, SortedList<double, double[][]>> Rings = new Dictionary<string, SortedList<double, double[][]>>();      // "ep|lowr" -> z -> his right thigh's outline (x, y)
    public sealed class Piece { public double[] p, G; public double[] f0, b0, Y0, w, lp, lG; public double endD = 9; }      // (r1203 band) rest frame for the skin, last attached

    public static string Load(string[] lines)
    {
        Back.Clear(); Rings.Clear(); CultureInfo ic = CultureInfo.InvariantCulture;
        foreach (string raw in lines)
        {
            string ln = raw.Trim(); if (ln.Length == 0 || ln[0] == ';') continue;
            string[] a = ln.Split(new char[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            if (a[0] == "back" && a.Length >= 5)
            {
                int n = int.Parse(a[4], ic); if (n < 3 || a.Length < 5 + 3 * n) continue;
                double[][] P = new double[n][];
                for (int i = 0; i < n; i++) P[i] = new double[] { double.Parse(a[5 + 3 * i], ic), double.Parse(a[6 + 3 * i], ic), double.Parse(a[7 + 3 * i], ic) };
                Back[a[1] + "|" + a[2] + "|" + a[3]] = P;
            }
            else if (a[0] == "ring" && a.Length >= 5)
            {
                double z = double.Parse(a[3], ic); int n = int.Parse(a[4], ic); if (n < 3 || a.Length < 5 + 2 * n) continue;
                double[][] P = new double[n][];
                for (int i = 0; i < n; i++) P[i] = new double[] { double.Parse(a[5 + 2 * i], ic), double.Parse(a[6 + 2 * i], ic) };
                string k = a[1] + "|" + a[2]; SortedList<double, double[][]> l;
                if (!Rings.TryGetValue(k, out l)) { l = new SortedList<double, double[][]>(); Rings[k] = l; }
                l[z] = P;
            }
        }
        return Back.Count + " back loops, " + Rings.Count + " thigh outlines";
    }

    static double Dot(double[] a, double[] b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    static double Dist(double[] a, double[] b) { return VISlingMath.Len(VISlingMath.Sub(a, b)); }
    static double[] CrossV(double[] a, double[] b) { return new double[] { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; }
    static double Cross2(double[] o, double[] a, double[] b) { return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]); }
    // 2D convex hull (monotone chain), counter-clockwise
    public static List<double[]> Hull(List<double[]> pts)
    {
        List<double[]> p = new List<double[]>(pts);
        p.Sort(delegate(double[] a, double[] b) { int c = a[0].CompareTo(b[0]); return c != 0 ? c : a[1].CompareTo(b[1]); });
        if (p.Count < 3) return p;
        List<double[]> lo = new List<double[]>(), hi = new List<double[]>();
        foreach (double[] q in p) { while (lo.Count >= 2 && Cross2(lo[lo.Count - 2], lo[lo.Count - 1], q) <= 0) lo.RemoveAt(lo.Count - 1); lo.Add(q); }
        for (int i = p.Count - 1; i >= 0; i--) { double[] q = p[i]; while (hi.Count >= 2 && Cross2(hi[hi.Count - 2], hi[hi.Count - 1], q) <= 0) hi.RemoveAt(hi.Count - 1); hi.Add(q); }
        lo.RemoveAt(lo.Count - 1); hi.RemoveAt(hi.Count - 1); lo.AddRange(hi);
        return lo;
    }
    // the hull pushed out by r (Minkowski sum with a 12-gon)
    public static List<double[]> Grow(List<double[]> h, double r)
    {
        List<double[]> q = new List<double[]>();
        foreach (double[] p in h) for (int k = 0; k < 12; k++) { double a = k * Math.PI / 6; q.Add(new double[] { p[0] + r * Math.Cos(a), p[1] + r * Math.Sin(a) }); }
        return Hull(q);
    }
    // the gun's box corners in the body frame (bit 0 = max x, 1 = max y, 2 = max z)
    public static double[][] Box(double[] G, double[] ctr, double[] mn, double[] mx)
    {
        double[] cm = { (mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, (mn[2] + mx[2]) / 2 };
        double[][] b = new double[8][];
        for (int i = 0; i < 8; i++)
            b[i] = VISlingMath.Add(ctr, VISlingMath.MulV(G, new double[] { ((i & 1) != 0 ? mx[0] : mn[0]) - cm[0], ((i & 2) != 0 ? mx[1] : mn[1]) - cm[1], ((i & 4) != 0 ? mx[2] : mn[2]) - cm[2] }));
        return b;
    }
    // a gun's swivel (front / rear) on its side against his back, at its middle height
    public static double[] Swivel(double[] G, double[] ctr, double[] mn, double[] mx, double along)
    {
        double[] cm = { (mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, (mn[2] + mx[2]) / 2 };
        double side = G[4] > 0 ? mx[1] : mn[1];      // the gun's Y axis points into his back (+ forward) or away
        return VISlingMath.Add(ctr, VISlingMath.MulV(G, new double[] { mn[0] + along * (mx[0] - mn[0]) - cm[0], side - cm[1], 0 }));
    }
    // (r1203 swivel) the swivel on the gun's real side (its map): that column's filled cell nearest the bore line, on the face
    // toward his back (the next columns out if that one is empty) - the box face can be cm off the gun (the M249's ammo box)
    public static double[] Swivel(double[] G, double[] ctr, double[] mn, double[] mx, double along, VISlingData.GunMap m)
    {
        if (m == null) return Swivel(G, ctr, mn, mx, along);
        double[] cm = { (mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, (mn[2] + mx[2]) / 2 };
        bool plus = G[4] > 0;
        int ix0 = (int)Math.Floor((mn[0] + along * (mx[0] - mn[0]) - m.x0) / m.step);
        for (int d = 0; d < m.nx; d++)
            for (int sg = 1; sg >= -1; sg -= 2)
            {
                if (d == 0 && sg < 0) continue;
                int ix = ix0 + sg * d; if (ix < 0 || ix >= m.nx) continue;
                int bk = -1; double bd = 1e9, bz = 0;
                for (int iz = 0; iz < m.nz; iz++)
                {
                    int k = ix * m.nz + iz; if (double.IsNaN(m.lo[k])) continue;
                    double zc = m.z0 + (iz + 0.5) * m.step, dd = Math.Abs(zc - m.bore);
                    if (dd < bd) { bd = dd; bk = k; bz = zc; }
                }
                if (bk < 0) continue;
                double x = m.x0 + (ix + 0.5) * m.step, y = plus ? m.hi[bk] : m.lo[bk];
                return VISlingMath.Add(ctr, VISlingMath.MulV(G, new double[] { x - cm[0], y - cm[1], bz - cm[2] }));
            }
        return Swivel(G, ctr, mn, mx, along);
    }
    // (r1203 band c) the user: "where are they here? what is holding those 2 guns right now?" - the sling left each gun
    // from its face against his back (hidden under it). Now each end leaves the gun's EDGE (its top or bottom at that
    // point along it, mid-thickness, 2 mm off it), whichever is nearer the body point the strap goes to: it shows coming
    // off the gun over his shoulder / round his side.
    public static double[] SwivelEdge(double[] G, double[] ctr, double[] mn, double[] mx, double along, VISlingData.GunMap m, double[] toward)
    {
        double[] cm = { (mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, (mn[2] + mx[2]) / 2 };
        double x = mn[0] + along * (mx[0] - mn[0]), zlo = mn[2], zhi = mx[2], ylo = (mn[1] + mx[1]) / 2, yhi = ylo;
        if (m != null)
        {
            int ix0 = (int)Math.Floor((x - m.x0) / m.step); bool found = false;
            for (int d = 0; d < m.nx && !found; d++)
                for (int sg = 1; sg >= -1 && !found; sg -= 2)
                {
                    int ix = ix0 + sg * d; if (ix < 0 || ix >= m.nx || (d == 0 && sg < 0)) continue;
                    int a = -1, b = -1;
                    for (int iz = 0; iz < m.nz; iz++) { if (double.IsNaN(m.lo[ix * m.nz + iz])) continue; if (a < 0) a = iz; b = iz; }
                    if (a < 0) continue;
                    x = m.x0 + (ix + 0.5) * m.step; zlo = m.z0 + a * m.step; zhi = m.z0 + (b + 1) * m.step;
                    ylo = (m.lo[ix * m.nz + a] + m.hi[ix * m.nz + a]) / 2; yhi = (m.lo[ix * m.nz + b] + m.hi[ix * m.nz + b]) / 2; found = true;
                }
        }
        double[] pl = VISlingMath.Add(ctr, VISlingMath.MulV(G, new double[] { x - cm[0], ylo - cm[1], zlo - 0.002 - cm[2] }));
        double[] ph = VISlingMath.Add(ctr, VISlingMath.MulV(G, new double[] { x - cm[0], yhi - cm[1], zhi + 0.002 - cm[2] }));
        if (toward == null) return ph;
        return Dist(pl, toward) <= Dist(ph, toward) ? pl : ph;
    }
    // the sling of a gun on his back: from one swivel round his body to the other (open path, body frame), or null.
    // push = out from the loop (a second sling over the first where they cross on his chest)
    public static List<double[]> BackPath(double[][] loop, double push, double[] G, double[] ctr, double[] mn, double[] mx, out double[] C) { return BackPath(loop, push, G, ctr, mn, mx, null, out C); }
    public static List<double[]> BackPath(double[][] loop, double push, double[] G, double[] ctr, double[] mn, double[] mx, VISlingData.GunMap gm, out double[] C)
    {
        int n = loop.Length; C = new double[3];
        foreach (double[] p in loop) for (int k = 0; k < 3; k++) C[k] += p[k] / n;
        double[][] P = new double[n][];
        for (int i = 0; i < n; i++) P[i] = VISlingMath.Add(loop[i], VISlingMath.Scale(VISlingMath.Norm(VISlingMath.Sub(loop[i], C)), push));
        double[] S1 = Swivel(G, ctr, mn, mx, FrontSwivel, gm), S2 = Swivel(G, ctr, mn, mx, RearSwivel, gm);      // (r1203 swivel) on the real gun
        double[] a = VISlingMath.Col(G, 0);
        double u1 = Dot(VISlingMath.Sub(S1, ctr), a), u2 = Dot(VISlingMath.Sub(S2, ctr), a);
        bool[] cut = new bool[n]; int nb = 0, best = -1; double bd = 1e9;
        for (int i = 0; i < n; i++)
        {
            if (P[i][1] >= C[1]) continue;      // his front: kept
            nb++; double u = Dot(VISlingMath.Sub(P[i], ctr), a);
            cut[i] = u > u2 - 0.01 && u < u1 + 0.01;      // on his back between the swivels: the gun is there
            double dd = Math.Abs(u - (u1 + u2) / 2); if (dd < bd) { bd = dd; best = i; }
        }
        if (nb == 0) return null;
        int rs = -1, rl = 0;      // the longest run of cut points round the loop
        for (int i = 0; i < n; i++)
        {
            if (!cut[i] || cut[(i - 1 + n) % n]) continue;
            int l = 0; while (l < n && cut[(i + l) % n]) l++;
            if (l > rl) { rl = l; rs = i; }
        }
        if (rs < 0) { rs = best; rl = 1; }
        if (rl >= n) return null;
        List<double[]> kept = new List<double[]>();
        for (int k = 0; k < n - rl; k++) kept.Add(P[(rs + rl + k) % n]);
        double[] e1 = kept[0], e2 = kept[kept.Count - 1];
        bool fwd = Dist(e1, S1) + Dist(e2, S2) <= Dist(e1, S2) + Dist(e2, S1);
        List<double[]> path = new List<double[]>();
        // (r1203 band c) each end off the gun's edge nearest the body point it goes to
        double[] E1 = SwivelEdge(G, ctr, mn, mx, fwd ? FrontSwivel : RearSwivel, gm, e1), E2 = SwivelEdge(G, ctr, mn, mx, fwd ? RearSwivel : FrontSwivel, gm, e2);
        path.Add(E1); path.AddRange(kept); path.Add(E2);
        return path;
    }
    // (r1203 V) the sling of the gun off his left shoulder, like a backpack strap: from the high swivel to the top of his
    // shoulder, down the front of it, under his arm, to the loop's lowest point on his back (behind the armpit), then
    // down to the low swivel. loop = the shoulder cap's outline (strap_loops.py "S")
    public static List<double[]> ShoulderPath(double[][] loop, double push, double[] G, double[] ctr, double[] mn, double[] mx, VISlingData.GunMap gm, out double[] C)
    {
        int n = loop.Length; C = new double[3];
        foreach (double[] p in loop) for (int k = 0; k < 3; k++) C[k] += p[k] / n;
        if (n < 4) return null;
        double[][] P = new double[n][];
        for (int i = 0; i < n; i++) P[i] = VISlingMath.Add(loop[i], VISlingMath.Scale(VISlingMath.Norm(VISlingMath.Sub(loop[i], C)), push));
        double[] S1 = Swivel(G, ctr, mn, mx, FrontSwivel, gm), S2 = Swivel(G, ctr, mn, mx, RearSwivel, gm);
        double[] hi = S1[2] >= S2[2] ? S1 : S2, lo = S1[2] >= S2[2] ? S2 : S1;
        int top = 0, bb = -1;
        for (int i = 0; i < n; i++)
        {
            if (P[i][2] > P[top][2]) top = i;
            if (P[i][1] < C[1] && (bb < 0 || P[i][2] < P[bb][2])) bb = i;
        }
        if (bb < 0 || bb == top) return null;
        int dir = P[(top + 1) % n][1] >= P[(top - 1 + n) % n][1] ? 1 : -1;      // over the front first
        bool hiFront = S1[2] >= S2[2];      // (r1203 band c) each end off the gun's edge nearest the body point it goes to
        // (r1203 hang) where the strap from the high swivel meets his back: the nearest loop point on his back that is
        // ABOVE the swivel by at least HangLift x its level distance - the strap that carries the gun pulls up onto the
        // shoulder (sl25 in game: the nearest point at any height was a flat link straight out from the stock to his
        // shoulder blade, like a plank). None that high: the loop's top.
        int a = top; double ad = 9;
        for (int i = 0; i < n; i++)
        {
            if (P[i][1] >= C[1] || P[i][2] <= P[bb][2] + 0.02) continue;
            double lx = P[i][0] - hi[0], ly = P[i][1] - hi[1];
            if (P[i][2] - hi[2] < HangLift * Math.Sqrt(lx * lx + ly * ly)) continue;
            double d = Dist(P[i], hi); if (d < ad) { ad = d; a = i; }
        }
        List<double[]> path = new List<double[]>(); path.Add(SwivelEdge(G, ctr, mn, mx, hiFront ? FrontSwivel : RearSwivel, gm, P[a]));
        for (int k = 0, i = a; k <= n; k++, i = (i + dir + n) % n) { path.Add(P[i]); if (i == bb) break; }      // up his back, over, down the front, under the arm
        path.Add(SwivelEdge(G, ctr, mn, mx, hiFront ? RearSwivel : FrontSwivel, gm, P[bb]));
        return path;
    }
    // his thigh's outline nearest z (2 cm steps)
    public static double[][] RingAt(SortedList<double, double[][]> l, double z)
    {
        double[][] best = null; double bd = 0.03;
        foreach (KeyValuePair<double, double[][]> kv in l) { double d = Math.Abs(kv.Key - z); if (d < bd) { bd = d; best = kv.Value; } }
        return best;
    }
    // a leg strap at height z: round his thigh and over the gun's section there (closed path, body frame)
    // (r1203 profile) the gun's own shape (side map) within band of height z, body-frame (x, y) points: what a strap at that
    // height goes round. Only its cells between local heights zlo..zhi (the barrel / receiver round the bore line: like a
    // thigh rig's strap through the holster, the grip and the magazine stay outside it)
    public static List<double[]> GunSection(VISlingData.GunMap m, double[] G, double[] ctr, double[] mn, double[] mx, double z, double band, double zlo, double zhi)
    {
        List<double[]> q = new List<double[]>();
        double[] cm = { (mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, (mn[2] + mx[2]) / 2 };
        for (int ix = 0; ix < m.nx; ix++)
            for (int iz = 0; iz < m.nz; iz++)
            {
                int k = ix * m.nz + iz; if (double.IsNaN(m.lo[k])) continue;
                double zc = m.z0 + (iz + 0.5) * m.step; if (zc < zlo || zc > zhi) continue;
                for (int c = 0; c < 8; c++)
                {
                    double[] l = { m.x0 + (ix + (c & 1)) * m.step, (c & 2) != 0 ? m.hi[k] : m.lo[k], m.z0 + (iz + ((c >> 2) & 1)) * m.step };
                    double[] p = VISlingMath.Add(ctr, VISlingMath.MulV(G, VISlingMath.Sub(l, cm)));
                    if (Math.Abs(p[2] - z) <= band) q.Add(new double[] { p[0], p[1], p[2] });
                }
            }
        return q;
    }
    public static List<double[]> RingPath(double[][] thigh, double z, double[][] box, out double[] C) { return RingPath(thigh, z, box, null, out C); }
    public static List<double[]> RingPath(double[][] thigh, double z, double[][] box, List<double[]> shape, out double[] C)
    {
        List<double[]> q = new List<double[]>();
        foreach (double[] p in thigh) q.Add(new double[] { p[0], p[1] });
        if (shape != null) foreach (double[] p in shape) q.Add(new double[] { p[0], p[1] });      // (r1203 profile) the gun's real shape
        int[] E = { 0, 1, 2, 3, 4, 5, 6, 7, 0, 2, 1, 3, 4, 6, 5, 7, 0, 4, 1, 5, 2, 6, 3, 7 };
        for (int e = 0; e < 24 && shape == null; e += 2)
        {
            double[] a = box[E[e]], b = box[E[e + 1]];
            if ((a[2] - z) * (b[2] - z) > 0 || Math.Abs(a[2] - b[2]) < 1e-9) continue;
            double t = (z - a[2]) / (b[2] - a[2]);
            q.Add(new double[] { a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t });
        }
        List<double[]> h = Grow(Hull(q), Out);
        List<double[]> path = new List<double[]>(); C = new double[] { 0, 0, z };
        foreach (double[] p in h) { path.Add(new double[] { p[0], p[1], z }); C[0] += p[0] / h.Count; C[1] += p[1] / h.Count; }
        return path;
    }
    // (r1203 band) one smooth band: the path resampled every Res, its sharp corners (a turn over CornerDeg within 3 cm: a
    // gun's edge, a swivel) kept and every run between them smoothed (Gaussian, Sigma); each run gets pieces end to end
    // (flush with its ends, Ext past a corner so the faces meet), closer where it bends (0.15 x its radius, SpMin..SpMax).
    // A piece: centred on the curve (dipped half its sagitta), along the chord over its length, its face out from C,
    // every other one Shim out (no flicker where they overlap). Each keeps its rest frame for the skin (f0 / b0 / Y0) and
    // its distance along the strap to the nearest end (endD; a ring: 9).
    public static List<Piece> Lay(List<double[]> path, bool closed, double[] C)
    {
        List<Piece> o = new List<Piece>(); if (path.Count < 2) return o;
        double step; List<double[]> R = Resample(path, closed, Res, out step);
        int n = R.Count; if (n < 2) return o;
        double totAll = closed ? n * step : (n - 1) * step;
        const int W = 6;      // 3 cm
        double[] turn = new double[n];
        for (int i = 0; i < n; i++)
        {
            int ia = i - W, ib = i + W;
            if (closed) { ia = (ia + n) % n; ib = ib % n; } else { if (ia < 0) ia = 0; if (ib > n - 1) ib = n - 1; if (ia == i || ib == i) continue; }
            double[] d1 = VISlingMath.Norm(VISlingMath.Sub(R[i], R[ia])), d2 = VISlingMath.Norm(VISlingMath.Sub(R[ib], R[i]));
            turn[i] = Math.Acos(Math.Max(-1, Math.Min(1, Dot(d1, d2)))) * 180 / Math.PI;
        }
        List<int> cuts = new List<int>();
        for (int i = 0; i < n; i++)
        {
            if (turn[i] < CornerDeg || (!closed && (i < 2 || i > n - 3))) continue;
            bool peak = true;
            for (int k = -W; k <= W && peak; k++)
            {
                if (k == 0) continue; int j = i + k; if (closed) j = ((j % n) + n) % n; else if (j < 0 || j >= n) continue;
                if (turn[j] > turn[i] || (turn[j] == turn[i] && k < 0)) peak = false;
            }
            if (peak && (cuts.Count == 0 || i - cuts[cuts.Count - 1] > 2)) cuts.Add(i);
        }
        int par = 0;
        if (closed && cuts.Count == 0) { LayRun(Smooth(R, true), true, false, false, C, 0, totAll, true, o, ref par); return o; }
        List<int> bd = new List<int>();
        if (!closed) { bd.Add(0); bd.AddRange(cuts); bd.Add(n - 1); }
        else { bd.AddRange(cuts); bd.Add(cuts[0] + n); }
        for (int r = 0; r + 1 < bd.Count; r++)
        {
            List<double[]> run = new List<double[]>();
            for (int i = bd[r]; i <= bd[r + 1]; i++) run.Add(R[i % n]);
            if (run.Count < 2) continue;
            bool c0 = closed || r > 0, c1 = closed || r + 2 < bd.Count;
            LayRun(Smooth(run, false), false, c0, c1, C, bd[r] * step, totAll, closed, o, ref par);
        }
        return o;
    }
    public const double Res = 0.005, CornerDeg = 50, Sigma = 0.012, SpMin = 0.012, SpMax = 0.026, PieceLen = 0.044, Ext = 0.006, Shim = 0.0002;
    static List<double[]> Resample(List<double[]> path, bool closed, double res, out double step)
    {
        int m = path.Count, segs = closed ? m : m - 1;
        double[] cum = new double[segs + 1];
        for (int i = 0; i < segs; i++) cum[i + 1] = cum[i] + Dist(path[i], path[(i + 1) % m]);
        double tot = cum[segs]; List<double[]> R = new List<double[]>(); step = 0;
        if (tot < 0.005) return R;
        int N = Math.Max(2, (int)Math.Round(tot / res)); step = tot / N;
        for (int k = 0; k < (closed ? N : N + 1); k++) R.Add(At(path, cum, closed, k * step, tot));
        return R;
    }
    // Gaussian smoothing; an open run keeps its two ends (points past them mirrored through them)
    static List<double[]> Smooth(List<double[]> P, bool loop)
    {
        int m = P.Count; double sg = Sigma / Res; int K = (int)Math.Ceiling(2.5 * sg);
        List<double[]> o = new List<double[]>();
        for (int i = 0; i < m; i++)
        {
            if (!loop && (i == 0 || i == m - 1)) { o.Add(P[i]); continue; }
            double[] acc = new double[3]; double ws = 0;
            for (int k = -K; k <= K; k++)
            {
                double w = Math.Exp(-0.5 * k * k / (sg * sg)); int j = i + k; double[] q;
                if (loop) q = P[((j % m) + m) % m];
                else if (j < 0) q = VISlingMath.Sub(VISlingMath.Scale(P[0], 2), P[Math.Min(m - 1, -j)]);
                else if (j > m - 1) q = VISlingMath.Sub(VISlingMath.Scale(P[m - 1], 2), P[Math.Max(0, 2 * (m - 1) - j)]);
                else q = P[j];
                acc = VISlingMath.Add(acc, VISlingMath.Scale(q, w)); ws += w;
            }
            o.Add(VISlingMath.Scale(acc, 1 / ws));
        }
        return o;
    }
    static void LayRun(List<double[]> P, bool loop, bool c0, bool c1, double[] C, double s0, double totAll, bool ring, List<Piece> o, ref int par)
    {
        int m = P.Count, segs = loop ? m : m - 1;
        double[] cum = new double[segs + 1];
        for (int i = 0; i < segs; i++) cum[i + 1] = cum[i] + Dist(P[i], P[(i + 1) % m]);
        double l = cum[segs]; if (l < 0.004) return;
        List<double> pos = new List<double>();
        if (loop)
        {
            List<double> st = new List<double>(); double x = 0;
            while (x < l) { double sp = SpacingAt(P, cum, true, x, l); st.Add(sp); x += sp; }
            double sum = 0; foreach (double sp in st) sum += sp;
            double acc = 0; foreach (double sp in st) { pos.Add(acc * l / sum); acc += sp; }
        }
        else
        {
            double a = PieceLen / 2 - (c0 ? Ext : 0), b = l - PieceLen / 2 + (c1 ? Ext : 0);
            if (b <= a + 0.002) pos.Add(l / 2);
            else
            {
                List<double> st = new List<double>(); double x = a;
                while (x < b - 1e-6) { double sp = SpacingAt(P, cum, false, x, l); st.Add(sp); x += sp; }
                double sum = 0; foreach (double sp in st) sum += sp;
                double acc = 0; pos.Add(a);
                foreach (double sp in st) { acc += sp; pos.Add(a + (b - a) * acc / sum); }
            }
        }
        double h = PieceLen / 2 * 0.8;
        foreach (double s in pos)
        {
            double[] p = At(P, cum, loop, s, l);
            double sa = loop ? s - h : Math.Max(0, s - h), sb = loop ? s + h : Math.Min(l, s + h);
            double[] X = VISlingMath.Norm(VISlingMath.Sub(At(P, cum, loop, sb, l), At(P, cum, loop, sa, l)));
            double[] rr = VISlingMath.Sub(p, C);
            double[] Y = VISlingMath.Norm(VISlingMath.Sub(rr, VISlingMath.Scale(X, Dot(rr, X))));
            if (VISlingMath.Len(X) < 0.5 || VISlingMath.Len(Y) < 0.5) continue;
            double[] Z = CrossV(X, Y); Y = CrossV(Z, X);
            double k = Curv(P, cum, loop, s, l), dip = Math.Min(0.002, 0.25 * (PieceLen / 2) * (PieceLen / 2) * k);
            p = VISlingMath.Add(p, VISlingMath.Scale(Y, -dip + ((par++ & 1) != 0 ? Shim : 0)));
            Piece pc = new Piece(); pc.p = p; pc.G = VISlingMath.Cols(X, Y, Z);
            pc.f0 = VISlingMath.Add(p, VISlingMath.Scale(X, 0.012)); pc.b0 = VISlingMath.Sub(p, VISlingMath.Scale(X, 0.012)); pc.Y0 = Y;
            double sg = s0 + s; pc.endD = ring ? 9 : Math.Max(0, Math.Min(sg, totAll - sg));
            o.Add(pc);
        }
    }
    // curvature at s (1/m): the turn between the chords 1 cm either side
    static double Curv(List<double[]> P, double[] cum, bool loop, double s, double l)
    {
        double h = 0.01;
        double a = loop ? s - h : Math.Max(0, s - h), b = loop ? s + h : Math.Min(l, s + h);
        if (b - a < 0.006) return 0;
        double[] pa = At(P, cum, loop, a, l), pm = At(P, cum, loop, s, l), pb = At(P, cum, loop, b, l);
        double[] d1 = VISlingMath.Norm(VISlingMath.Sub(pm, pa)), d2 = VISlingMath.Norm(VISlingMath.Sub(pb, pm));
        if (VISlingMath.Len(d1) < 0.5 || VISlingMath.Len(d2) < 0.5) return 0;
        return Math.Acos(Math.Max(-1, Math.Min(1, Dot(d1, d2)))) / ((b - a) / 2);
    }
    static double SpacingAt(List<double[]> P, double[] cum, bool loop, double s, double l)
    {
        double k = Curv(P, cum, loop, s, l);
        return k < 1e-6 ? SpMax : Math.Max(SpMin, Math.Min(SpMax, 0.15 / k));
    }
    static double[] At(List<double[]> path, double[] cum, bool closed, double s, double tot)
    {
        int m = path.Count, segs = cum.Length - 1;
        if (closed) { s %= tot; if (s < 0) s += tot; } else s = Math.Max(0, Math.Min(tot, s));
        int i = 0; while (i < segs - 1 && cum[i + 1] < s) i++;
        double l = cum[i + 1] - cum[i], t = l > 1e-9 ? (s - cum[i]) / l : 0;
        double[] a = path[i], b = path[(i + 1) % m];
        return new double[] { a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t };
    }
}

public class VISling : Script
{
    // ------------------------------------------------------------------ settings (scripts\VISling.ini)
    bool Enabled = true, ShowSmg = true, ShowLong = true, ShowHeavy = true, HideInCars = true, HideOnBikes = false;
    bool OutfitTable = true, StackVisibleOnly = true, UseRelief = true, UseProfile = true;      // (r1203 relief, r1203 profile)
    bool KeepPlaces = true;      // (r1203 hang) each gun stays on its own shoulder when another is drawn
    bool UseLean = true; double LeanPivot = 0.50, LeanLow = 0.0, MaxLean = 12;      // (r1203 lean)
    bool UseFit = true; readonly Dictionary<string, VISlingMath.Place> fitPl = new Dictionary<string, VISlingMath.Place>();      // (r1203 fit)
    VISlingMath.Place PlaceFor(Gun g, int at)
    {
        if (!UseFit || g == null || at < 0 || at > 3) return places[at];
        bool solo = at == 2 && g.cls == CLS_HEAVY && heavySolo;
        bool solo1 = !solo && backSolo && g.cls != CLS_HEAVY && at >= 0 && at <= 1;      // (1.2.4) one long gun alone: across the middle of his back, not off one shoulder
        string k = at + "|" + g.mname + "|" + episode + (solo ? "|solo" : solo1 ? "|solo1" : ""); VISlingMath.Place p;
        if (fitPl.TryGetValue(k, out p) && p.name == places[at].name && p.bone == places[at].bone) return p;
        p = places[at].Copy(); p.pitch += VISlingData.PitchOf(g.mname, episode, at);
        if (at == 2 && g.cls == CLS_HEAVY) p.c[2] += HeavyDrop;      // (heavy2) the RPG across his back: its own height (the fit rows assume it)
        if (solo1) { p.c[0] = SoloX; p.c[2] += SoloDrop; p.tilt = SoloTilt; }
        if (solo) { p.c[0] = HeavySoloX; p.c[2] += HeavySoloDrop; p.tilt = HeavySoloTilt; }      // (1.2.4) nothing else on his back: the middle of it
        fitPl[k] = p;
        return p;
    }
    bool Straps = true;      // (r1203 straps) the slings and the SMG's leg straps
    bool BackStraps = false;      // (sl48) the slings of the guns on his back (off: only the SMG's thigh rig has straps)
    double SmgStrapLow = 0.60, SmgStrapLowMin = -0.44;      // (1.2.4) was 0.72 / -0.62: by the knee the band hung loose round the gun
    double SmgStrapGrow = 0.02;      // (1.2.4) the thigh rig's bands sank into his trousers (W08): the bind-pose outline pushed out this far
    bool strapFake; int strapImgAt, MaxStrapPieces = 160;      // (1209 B20) pieces in one strap at most (a thigh rig is ~80): over it, every n-th is left out
    double BackSurface = 0.17, Gap = 0.012, FrameTolerance = 25.0, WaitCalib = 20.0;
    string EulerOrder = "auto", CalibModel = "w_grenade";
    const string DefaultOrder = "ZYX"; const int DefaultSign = 1;      // used until / unless the probe has measured it

    readonly VISlingMath.Place[] places = new VISlingMath.Place[5];
    const int SMG_PLACE = 4;
    static readonly int[] BackOrder = { 0, 1, 2, 3 };

    // ------------------------------------------------------------------ state
    const int CLS_NONE = 0, CLS_LONG = 1, CLS_HEAVY = 2, CLS_SMG = 3;
    class Gun
    {
        public int type, slot, cls, model, place = -1, at = -1; public string mname = "?";      // place = its rank on the back, at = where it sits now
        public double[] mn, mx; public bool dims; public double rel;      // rel (r1203): how much closer it rests than its box
        public GTA.Object obj; public bool shown; public string key = "";
        public double loadAt = -1, retryAt, stk; public int fails;
        public double[] G, ctr;      // (r1203 straps) where it sits now: its axes and box centre in the body frame
        public string stKey = ""; public double stVal;      // (r1203 profile) its stack on the guns under it, cached
        public double stLean;      // (r1203 lean) and its lean on them (deg)
        public double stSide;      // (r1203 hang) and how far it slid sideways off them (m, body x)
        public double[] piv, mvG, mvCtr;      // (r1203 band) its high swivel (it swings about it) and where it was last attached
        public List<GTA.Object> sp = new List<GTA.Object>(); public List<VISlingStrap.Piece> spWant; public string spKey = ""; public bool spShown, spAttached; public double spLook;
    }
    readonly Dictionary<int, Gun> guns = new Dictionary<int, Gun>();      // by weapon slot
    static readonly int[] ScanSlots = { 5, 6, 3, 7, 4 };                  // rifle, sniper, shotgun, heavy, SMG: the thin guns sit under the bulky ones
    readonly Dictionary<int, string> hashName = new Dictionary<int, string>();
    readonly Dictionary<int, bool> noModelSaid = new Dictionary<int, bool>();
    readonly string dir, log, calFile, objFile;
    readonly Stopwatch sw = Stopwatch.StartNew();
    bool duffel;
    Ped lastPed; int episode = -1; double lastScan = -9, lastTest = -9, startAt; bool cleaned; string hideWhy = "";
    double backSurf = 0.17; string backWhy = "";
    int curUppr, curLowr, strapModel, strapState, strapFails; double strapLoadAt = -1; bool strapSlow;      // (r1203 straps)

    // the attach convention (measured)
    string order = DefaultOrder; int sign = DefaultSign, qmode = 0, offMode = 0; bool calDone, calForced; double calErr = -1;
    readonly Dictionary<int, double[]> measFrame = new Dictionary<int, double[]>(), measPos = new Dictionary<int, double[]>();
    int calStep = -1, calTicks, calFails, calModel; double calAt, calHead; GTA.Object calObj; List<int> calBones = new List<int>(); int calBoneI;
    readonly Vector3[] cp = new Vector3[5]; readonly double[][] cq = new double[5][];
    static readonly double[] Probe = { 0.3, 0.5, 0.7 };
    const double ProbeOff = 0.10;

    public VISling()
    {
        dir = AppDomain.CurrentDomain.BaseDirectory;
        log = Path.Combine(dir, "scripts\\VISling.log");
        calFile = Path.Combine(dir, "scripts\\VISling.calib");
        objFile = Path.Combine(dir, "scripts\\VISling.objs");
        try { File.Delete(log); } catch { }
        VISlingData.InitDims();
        fitPl.Clear(); for (int i = 0; i < places.Length; i++) places[i] = ParsePlace(VISlingData.PlaceNames[i], VISlingData.PlaceDefaults[i], null);
        OptInit(); LoadIni();
        LoadCalib();
        LoadGrips();      // (sl41) the grips measured before
        string sf = Path.Combine(dir, "scripts\\VISling.straps");      // (r1203 straps)
        try { if (File.Exists(sf)) Log("straps: " + VISlingStrap.Load(File.ReadAllLines(sf))); else Log("no VISling.straps: no straps"); } catch (Exception ex) { Log("straps: " + ex.Message); }
        string gf = Path.Combine(dir, "scripts\\VISling.guns");      // (r1203 profile)
        try { if (File.Exists(gf)) Log("guns: " + VISlingData.LoadMaps(File.ReadAllLines(gf))); else Log("no VISling.guns: crossed guns stack by their boxes"); } catch (Exception ex) { Log("guns: " + ex.Message); }
        try { strapModel = new Model("cj_r_icon_flag").Hash; } catch { }
        startAt = Now();
        Log("VI Sling 2026-12-03: " + (calDone ? "attach order " + order + (sign > 0 ? "+" : "-") + " (VISling.calib)" : "attach order not measured yet"));
        Interval = Enabled ? 0 : 250;      // (opt) switched off: a slow tick that only watches the ini
        Tick += OnTick;
    }
    void Log(string s) { try { File.AppendAllText(log, DateTime.Now.ToString("HH:mm:ss ") + s + "\r\n"); } catch { } }
    double Now() { return sw.Elapsed.TotalSeconds; }
    static string F(double v) { return v.ToString("0.000", CultureInfo.InvariantCulture); }
    static string V(double[] v) { return F(v[0]) + " " + F(v[1]) + " " + F(v[2]); }
    static string V(Vector3 v) { return F(v.X) + " " + F(v.Y) + " " + F(v.Z); }
    static double[] D3(Vector3 v) { return new double[] { v.X, v.Y, v.Z }; }

    // ------------------------------------------------------------------ settings
    VISlingMath.Place ParsePlace(string name, string s, VISlingMath.Place fallback)
    {
        try { return VISlingData.ParsePlace(name, s); }
        catch (Exception ex) { Log("ini " + name + ": " + ex.Message + " - kept the default"); return fallback; }
    }
    // (opt 2026-12-03) the in-game options (VIOptions: hold V / pad Back, OPTIONS - GUNS ON THE BODY) write
    // scripts\VISling.ini: it is read again within 2 s of a change (its write time); Enabled=0 = everything of ours off him
    string optIni; DateTime optStamp; int optAt;
    DateTime OptStampNow() { try { if (Disk.Same(optIni, optStamp)) return optStamp; return File.Exists(optIni) ? File.GetLastWriteTimeUtc(optIni) : DateTime.MinValue; } catch { return optStamp; } }
    void OptInit() { optIni = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, @"scripts\VISling.ini"); optStamp = OptStampNow(); optAt = Environment.TickCount; }
    bool OptChanged()
    {
        int t = Environment.TickCount; if (unchecked(t - optAt) < 2000) return false; optAt = t;
        DateTime st = OptStampNow(); if (st == optStamp) return false; optStamp = st; return true;
    }
    void OptReload(Ped me)
    {   // every gun placed and strapped again by the new switches (the "reload" test's way)
        bool was = Enabled, wasDraw = DrawAnims; LoadIni();
        foreach (Gun g in guns.Values) { g.key = ""; g.spKey = ""; if (!Straps) StrapDrop(g); }
        if (was && !Enabled) { SlingOff(me, "switched off in the options"); Interval = 250; }
        else if (!was && Enabled) { lastScan = -9; Interval = 0; Log("switched on in the options"); }
        else if (Enabled && wasDraw && !DrawAnims && drSt != 0) DrawAbort(me, CurrentInHand(me), "draw animations off in the options");
    }
    void SlingOff(Ped me, string why)
    {   // a draw / holster under way stopped (his gun back in his hand, seen), the probes gone, every gun and strap off him
        if (drSt != 0) DrawAbort(me, CurrentInHand(me), why);
        if (drOutU != null) { try { if (drOutHold) Function.Call("CLEAR_CHAR_SECONDARY_TASK", me); } catch { } drOutU = null; drOutHold = false; }
        DelObj(tlH); DelObj(tlL); DelObj(tlS); tlH = null; tlL = null; tlS = null; tlAt = -2;
        if (gripProbe != null) { DelObj(gripProbe); gripProbe = null; }
        gripN = 0;
        WeaponVisible(me, true);
        DropAll(why); CalAbort();
    }
    void LoadIni()
    {
        string ini = Path.Combine(dir, @"scripts\VISling.ini");
        try
        {
            if (!File.Exists(ini)) { Log("no VISling.ini - defaults"); return; }
            foreach (string ln in File.ReadAllLines(ini))
            {
                string[] kv = ln.Split(new char[] { '=' }, 2); if (kv.Length != 2) continue;
                string k = kv[0].Trim().ToLowerInvariant(), v = kv[1].Split(';')[0].Trim(); if (k.StartsWith(";") || k.StartsWith("[")) continue;
                bool b = v == "1" || v.ToLowerInvariant() == "true"; double d;
                bool isNum = double.TryParse(v, NumberStyles.Float, CultureInfo.InvariantCulture, out d);
                if (k == "enabled") Enabled = b;
                else if (k == "showsmg") ShowSmg = b;
                else if (k == "showlong") ShowLong = b;
                else if (k == "showheavy") ShowHeavy = b;
                else if (k == "hideincars") HideInCars = b;
                else if (k == "hideonbikes") HideOnBikes = b;
                else if (k == "outfittable") OutfitTable = b;
                else if (k == "stackvisibleonly") StackVisibleOnly = b;
                else if (k == "keepplaces") KeepPlaces = b;      // (r1203 hang)
                else if (k == "drawanims") DrawAnims = b;      // (r1203 draw)
                else if (k == "drawspeed" && isNum) DrawSpeed = Math.Max(0.3, d);
                else if (k == "gameclipspeed" && isNum) GameClipSpeed = Math.Max(0.3, d);
                else if (k == "drawhide" && isNum) DrawHide = (int)d;
                else if (k == "backsurface" && isNum) BackSurface = d;
                else if (k == "gap" && isNum) Gap = d;
                else if (k == "relief") UseRelief = b;      // (r1203)
                else if (k == "fit") { UseFit = b; fitPl.Clear(); }      // (r1203 fit)
                else if (k == "profile") UseProfile = b;      // (r1203 profile)
                else if (k == "lean") UseLean = b;      // (r1203 lean)
                else if (k == "leanpivot" && isNum) LeanPivot = d;
                else if (k == "leanlow" && isNum) LeanLow = d;
                else if (k == "maxlean" && isNum) MaxLean = d;
                else if (k == "straps") Straps = b;      // (r1203 straps)
                else if (k == "backstraps") BackStraps = b;      // (sl48)
                else if (k == "maxstrappieces" && isNum) MaxStrapPieces = Math.Max(10, (int)d);
                else if (k == "smgstraplow" && isNum) SmgStrapLow = Math.Max(0.3, Math.Min(0.8, d));      // (1.2.4)
                else if (k == "smgstraplowmin" && isNum) SmgStrapLowMin = Math.Max(-0.62, Math.Min(-0.25, d));
                else if (k == "smgstrapgrow" && isNum) SmgStrapGrow = Math.Max(0, Math.Min(0.08, d));      // (1.2.4)      // (1209 B20)
                else if (k == "drawdiag") DrawDiag = b;      // (release) the draw timeline logs, for tests
                else if (k == "skin") UseSkin = b;      // (r1203 band)
                else if (k == "sway") UseSway = b;
                else if (k == "heavyplace" && isNum) HeavyPlace = (int)d;      // (heavy)
                else if (k == "heavydrop" && isNum) { HeavyDrop = d; fitPl.Clear(); }
                else if (k == "solox" && isNum) { SoloX = d; fitPl.Clear(); }      // (1.2.4)
                else if (k == "solodrop" && isNum) { SoloDrop = d; fitPl.Clear(); }
                else if (k == "solotilt" && isNum) { SoloTilt = d; fitPl.Clear(); }
                else if (k == "heavysolox" && isNum) { HeavySoloX = d; fitPl.Clear(); }      // (1.2.4)
                else if (k == "heavysolodrop" && isNum) { HeavySoloDrop = d; fitPl.Clear(); }
                else if (k == "heavysolotilt" && isNum) { HeavySoloTilt = d; fitPl.Clear(); }      // (heavy2)
                else if (k == "skinscale" && isNum) SkinScale = d;
                else if (k == "swayscale" && isNum) SwayScale = d;
                else if (k == "strapdetach") StrapDetach = b;
                else if (k == "maxmoves" && isNum) MaxMoves = (int)d;
                else if (k == "frametolerance" && isNum) FrameTolerance = d;
                else if (k == "waitcalib" && isNum) WaitCalib = d;
                else if (k == "eulerorder") EulerOrder = v;
                else if (k == "calibmodel" && v.Length > 0) CalibModel = v;
                else
                    for (int i = 0; i < VISlingData.PlaceNames.Length; i++)
                        if (k == VISlingData.PlaceNames[i].ToLowerInvariant()) places[i] = ParsePlace(VISlingData.PlaceNames[i], v, places[i]);
            }
            Log("ini: Enabled " + Enabled + ", ShowSmg " + ShowSmg + ", HideInCars " + HideInCars + ", HideOnBikes " + HideOnBikes + ", BackSurface " + F(BackSurface) + ", Gap " + F(Gap) + ", EulerOrder " + EulerOrder);
        }
        catch (Exception ex) { Log("ini: " + ex.Message); optStamp = DateTime.MinValue; }      // (opt) read again at the next check
        ApplyForcedOrder();
    }
    void ApplyForcedOrder()
    {
        string e = (EulerOrder ?? "").Trim().ToUpperInvariant(); if (e.Length < 3 || e == "AUTO") { calForced = false; return; }
        string o = e.Substring(0, 3); if (Array.IndexOf(VISlingMath.Orders, o) < 0) { Log("EulerOrder " + e + "? (XYZ..ZYX, + or -)"); return; }
        order = o; sign = e.EndsWith("-") ? -1 : 1; calForced = true; Log("attach order forced: " + order + (sign > 0 ? "+" : "-"));
    }
    void LoadCalib()
    {
        try
        {
            if (!File.Exists(calFile)) return;
            string o = null; int s = 1, qm = 0, om = 0; double err = -1;
            foreach (string raw in File.ReadAllLines(calFile))
            {
                string[] a = raw.Trim().Split(' '); if (a.Length < 2) continue;
                CultureInfo ic = CultureInfo.InvariantCulture;
                if (a[0] == "order") o = a[1];
                else if (a[0] == "sign") s = int.Parse(a[1], ic);
                else if (a[0] == "qmode") qm = int.Parse(a[1], ic);
                else if (a[0] == "offmode") om = int.Parse(a[1], ic);
                else if (a[0] == "err") err = double.Parse(a[1], ic);
                else if (a[0] == "frame" && a.Length >= 14)
                {
                    int bone = int.Parse(a[1], ic); double[] m = new double[9], p = new double[3];
                    for (int i = 0; i < 9; i++) m[i] = double.Parse(a[2 + i], ic);
                    for (int i = 0; i < 3; i++) p[i] = double.Parse(a[11 + i], ic);
                    measFrame[bone] = m; measPos[bone] = p;
                }
            }
            if (o != null && Array.IndexOf(VISlingMath.Orders, o) >= 0 && !calForced) { order = o; sign = s; qmode = qm; offMode = om; calErr = err; calDone = true; }
            if (calForced) calDone = true;
        }
        catch (Exception ex) { Log("calib file: " + ex.Message); }
    }
    void SaveCalib()
    {
        try
        {
            List<string> l = new List<string>();
            l.Add("; VI Sling: ATTACH_OBJECT_TO_PED's rotation order, measured " + DateTime.Now.ToString("yyyy-MM-dd HH:mm") + " (delete this file to measure again)");
            l.Add("order " + order); l.Add("sign " + sign); l.Add("qmode " + qmode); l.Add("offmode " + offMode); l.Add("err " + F(calErr));
            foreach (KeyValuePair<int, double[]> kv in measFrame)
            {
                string t = "frame " + kv.Key; foreach (double x in kv.Value) t += " " + x.ToString("0.0000", CultureInfo.InvariantCulture);
                double[] p; if (!measPos.TryGetValue(kv.Key, out p)) p = new double[3];
                foreach (double x in p) t += " " + x.ToString("0.0000", CultureInfo.InvariantCulture);
                l.Add(t);
            }
            File.WriteAllLines(calFile, l.ToArray());
        }
        catch (Exception ex) { Log("calib save: " + ex.Message); }
    }

    // ------------------------------------------------------------------ the game
    int Episode() { try { return Function.Call<int>("GET_CURRENT_EPISODE"); } catch { return 0; } }
    static string WName(int t)
    {
        switch (t)
        {
            case 7: return "Pistol"; case 9: return "Combat Pistol"; case 10: return "Pump Shotgun"; case 11: return "Combat Shotgun";
            case 12: return "Micro SMG"; case 13: return "SMG"; case 14: return "Assault Rifle"; case 15: return "Carbine Rifle";
            case 16: return "Combat Sniper"; case 17: return "Sniper Rifle"; case 18: return "Rocket Launcher"; case 20: return "Minigun";
            case 21: return "Grenade Launcher"; case 22: return "Assault Shotgun"; case 26: return "Sawed-off Shotgun"; case 27: return "Automatic 9mm";
            case 29: return ".44 Pistol"; case 30: return "Explosive Shotgun"; case 31: return "Auto Shotgun"; case 32: return "Assault SMG";
            case 33: return "Gold SMG"; case 34: return "Light Machine Gun"; case 35: return "Advanced Sniper";
        }
        return "weapon " + t;
    }
    // by the game's own slot of the weapon (WeaponInfo.xml of the running episode)
    int ClassOf(int slot)
    {
        switch (slot) { case 3: case 5: case 6: return CLS_LONG; case 7: return CLS_HEAVY; case 4: return CLS_SMG; }
        return CLS_NONE;
    }
    bool ClassShown(int cls) { return cls == CLS_LONG ? ShowLong : cls == CLS_HEAVY ? ShowHeavy : cls == CLS_SMG ? ShowSmg : false; }
    string ModelName(int hash)
    {
        string n; if (hashName.TryGetValue(hash, out n)) return n;
        foreach (string k in VISlingData.GunDims.Keys) { try { hashName[new Model(k).Hash] = k; } catch { } }
        return hashName.TryGetValue(hash, out n) ? n : "0x" + hash.ToString("X8");
    }
    bool GunSize(Gun g)
    {
        // the table (exact vertex bounds) unless the running model's own size says it was replaced by a mod
        List<VISlingData.Dims> l; VISlingData.Dims pick = null;
        if (VISlingData.GunDims.TryGetValue(g.mname, out l)) { foreach (VISlingData.Dims d in l) if (d.ep == episode) pick = d; if (pick == null) foreach (VISlingData.Dims d in l) if (d.ep < 0) pick = d; }
        double[] rmn = null, rmx = null;
        try
        {
            GTA.Native.Pointer a = typeof(Vector3), b = typeof(Vector3); Function.Call("GET_MODEL_DIMENSIONS", g.model, a, b);
            Vector3 mn = (Vector3)a, mx = (Vector3)b; double len = mx.X - mn.X;
            if (len > 0.12 && len < 2.5 && mx.Y - mn.Y < 0.5 && mx.Z - mn.Z < 0.8) { rmn = D3(mn); rmx = D3(mx); }
        }
        catch { }
        if (pick != null)
        {
            double tl = pick.mx[0] - pick.mn[0];
            if (rmn != null && Math.Abs((rmx[0] - rmn[0]) - tl) > 0.15 * tl) { g.mn = rmn; g.mx = rmx; Log(g.mname + ": the game's model is " + F(rmx[0] - rmn[0]) + " m long, not " + F(tl) + " (a replaced model?) - its own size"); }
            else { g.mn = pick.mn; g.mx = pick.mx; }
            return true;
        }
        if (rmn != null) { g.mn = rmn; g.mx = rmx; return true; }
        // unknown and no size: a rifle's
        g.mn = new double[] { -0.45, -0.025, -0.1 }; g.mx = new double[] { 0.45, 0.025, 0.15 };
        Log(g.mname + ": no size known - a rifle's used");
        return true;
    }
    // his back: the outfit's own (vanilla drawables) or BackSurface, further out over a bag / parachute
    void BackSurfaceNow(Ped me)
    {
        double s = BackSurface; string why = "BackSurface";
        int ep = episode < 0 ? 0 : Math.Min(episode, 2);
        try { curUppr = Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION", me, 1); curLowr = Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION", me, 2); } catch { }      // (r1203 straps)
        if (OutfitTable)
        {
            try
            {
                int u = Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION", me, 1);
                if (u >= 0 && u < VISlingData.UpprBack[ep].Length) { s = Math.Max(0.13, VISlingData.UpprBack[ep][u]); why = "outfit uppr_" + u.ToString("000"); }
            }
            catch { }
        }
        for (int i = 0; i < VISlingData.BagBack.GetLength(0); i++)
        {
            if ((int)VISlingData.BagBack[i, 0] != ep) continue;
            try
            {
                int d = Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION", me, (int)VISlingData.BagBack[i, 1]);
                int need = (int)VISlingData.BagBack[i, 4];      // (r1203 chute) only with that weapon in his hand
                if (d == (int)VISlingData.BagBack[i, 2] && need > 0) { GTA.Native.Pointer wp = typeof(int); Function.Call("GET_CURRENT_CHAR_WEAPON", me, wp); if ((int)wp != need) continue; }
                if (d == (int)VISlingData.BagBack[i, 2] && VISlingData.BagBack[i, 3] > s) { s = VISlingData.BagBack[i, 3]; why = (VISlingData.BagBack[i, 1] == 3 ? "suse_" : "sus2_") + d.ToString("000") + " (bag)"; }
            }
            catch { }
        }
        if (Math.Abs(s - backSurf) > 0.001 || why != backWhy) { backSurf = s; backWhy = why; Log("back surface " + F(s) + " m (" + why + ")"); }
    }

    // ------------------------------------------------------------------ frame
    void OnTick(object sender, EventArgs e) { try { Frame(); } catch (Exception ex) { Log("err " + ex.Message); } }
    // (police 2026-12-03) the guns a cop can see on his body, for VI HUD's police stop (AppDomain "VISling.Seen": tick, long
    // guns, SMGs, rocket launchers shown right now; stale after a second = none, e.g. VI Sling switched off)
    double pubAt;
    void Publish(double now)
    {
        if (now - pubAt < 0.2) return; pubAt = now; int lg = 0, sm = 0, hv = 0;
        foreach (Gun g in guns.Values) if (g.obj != null && g.shown) { if (g.cls == CLS_HEAVY) hv++; else if (g.cls == CLS_SMG) sm++; else lg++; }
        try { AppDomain.CurrentDomain.SetData("VISling.Seen", new int[] { Environment.TickCount, lg, sm, hv }); } catch { }
    }
    // Hidden strap links still use the game's finite object pool. Release only the
    // cosmetic chains before mission scripts or indoor activities need their actors.
    bool reserveObjects;
    double nextRoomCheck;
    bool indoors;
    void CheckObjectBudget(Ped me, double now)
    {
        bool mission;
        try { mission = Function.Call<bool>("GET_MISSION_FLAG"); }
        catch { mission = true; }
        if (mission) nextRoomCheck = 0;
        if (!mission && (now >= nextRoomCheck || nextRoomCheck - now > .3))
        {
            try {
                GTA.Native.Pointer room = typeof(int);
                Function.Call("GET_INTERIOR_FROM_CHAR", me, room);
                indoors = (int)room != 0 || Function.Call<bool>("IS_MINIGAME_IN_PROGRESS");
            } catch { indoors = true; }
            nextRoomCheck = now + .25;
        }
        reserveObjects = mission || indoors;
        if (!reserveObjects) return;
        foreach (Gun g in guns.Values)
            if (g.sp.Count != 0 || g.spWant != null) StrapDrop(g);
    }
    void Frame()
    {
        Ped me = null; try { me = Player.Character; } catch { }
        if (me == null || !me.Exists()) { if (guns.Count > 0) DropAll("no player"); return; }
        if (lastPed == null || me != lastPed)
        {   // (1207b, Nexus bug 1187679: "if i load if im not holding a weapon my character is bugged, when i go out its fine")
            // a save load or a character switch makes a new ped: no draw, hand-over, thigh probe or timeline of the old one
            // may survive it (a half-applied draw is what left him looking wrong until the world reloaded)
            if (guns.Count > 0) DropAll("player changed");
            CalAbort();
            int wasDraw = drSt; double wasTl = tlAt;
            if (drSt != 0) DrawAbort(me, 0, "player changed");
            tlAt = -2;
            if (gripProbe != null) { DelObj(gripProbe); gripProbe = null; }
            if (wasDraw != 0 || wasTl != -2) Log("load/switch: draw state cleared (drSt " + wasDraw + " -> 0, tlAt " + wasTl + " -> -2)");
            nextRoomCheck = 0; lastPed = me; episode = Episode(); Log("player ped, episode " + episode);
        }
        double now = Now();
        if (now - lastTest > 0.25) { lastTest = now; TestHook(me); }
        if (gripN > 0) { gripN--; GripLog(me); if (gripN == 0 && gripProbe != null) { DelObj(gripProbe); gripProbe = null; } }      // (r1203 draw) test: the gun in his hand, every frame
        if (OptChanged()) OptReload(me);      // (opt) the in-game options
        if (!Enabled) { if (guns.Count > 0 || calObj != null || drSt != 0 || drOutU != null || tlAt != -2 || gripProbe != null) SlingOff(me, "off"); return; }
        CheckObjectBudget(me, now);
        if (!cleaned && now - startAt > 1.0) { cleaned = true; CleanLeftovers(me); }
        bool dead = false; try { dead = !me.isAlive || Function.Call<bool>("IS_CHAR_DEAD", me); } catch { }
        if (dead) { if (guns.Count > 0) DropAll("dead"); CalAbort(); return; }
        if (now - lastScan > 0.25) { lastScan = now; Scan(me); BackSurfaceNow(me); }
        if (!calDone) CalTick(me, now);
        bool ready = calDone || now - startAt > WaitCalib;
        string why = HideReason(me);
        if (why != hideWhy) { hideWhy = why; Log(why.Length > 0 ? "hidden: " + why : "shown"); }
        SkinTick(me, now);      // (r1203 band)
        int cur = CurrentInHand(me);
        DrawTick(me, cur, now, why);      // (r1203 draw)
        // the back's stack: each gun sits on the shown guns under it. With StackVisibleOnly the shown guns also move up the
        // placements (the rifle in his hands -> the shotgun takes the main diagonal, like GTA 6), otherwise each keeps its own.
        double relUnder = 1; int vis = 0; List<Gun> below = new List<Gun>();      // (r1203 profile) the guns under the next one
        // Reserve the back for a worn robbery bag. Expire on script unload.
        if (now == lastScan) {
            object stamp=AppDomain.CurrentDomain.GetData("VI.DuffelWorn");
            duffel=stamp is int && unchecked((uint)(Environment.TickCount-(int)stamp))<800u;
        }
        bool relOk = UseRelief && backWhy.StartsWith("outfit");      // (r1203) not over a bag / parachute / BackSurface
        foreach (int pi in BackOrder)
        {
            Gun g = GunAt(pi); if (g == null) continue;
            bool want = ready && why.Length == 0 && g.type != cur && ClassShown(g.cls), bvis = true;
            if (drSt != 0 && g == drG) { want = ready && why.Length == 0 && ClassShown(g.cls); bvis = drBackVis; }      // (r1203 draw) it stays where it hangs, hidden while it is in his hand
            if (duffel) want = false;
            int at = StackVisibleOnly && want && !KeepPlaces ? BackOrder[vis] : pi;      // (r1203 hang) KeepPlaces: its own shoulder
            double relCap = at == 2 && g.cls == CLS_HEAVY ? 1 : relUnder;      // (heavy2) across the hung guns: StackOn's real shapes decide
            double rel = relOk ? Math.Min(relCap, UseFit ? VISlingData.ReliefOf(g.mname, episode, at, curUppr) : VISlingData.ReliefOf(g.mname, episode, at)) : 0;
            Show(me, g, want, now, want ? StackOn(g, at, rel, below) : 0, at, rel, bvis);
            if (want) vis++;
            if (!StackVisibleOnly || want) { below.Add(g); relUnder = Math.Min(relUnder, rel); }
        }
        Gun s = GunAt(SMG_PLACE);
        if (s != null) Show(me, s, ready && why.Length == 0 && s.type != cur && ClassShown(s.cls), now, 0, SMG_PLACE, 0, true);
        Publish(now);      // (police) what a cop can see on him
        CountFrame();      // (r1203 band)
    }
    // (r1203 profile) how far out a gun at placement `at` (resting `rel` closer than its box) sits on the guns under it: on
    // each one by their real shapes where they cross (VISlingMath.Under), the highest of those; no map / not placed yet:
    // that gun's whole width. Cached until the guns under it or its place change.
    double StackOn(Gun g, int at, double rel, List<Gun> below)
    {
        if (at < 0 || below.Count == 0 || !places[at].stack) { g.stLean = 0; g.stSide = 0; g.stKey = ""; return 0; }
        System.Text.StringBuilder kb = new System.Text.StringBuilder(); kb.Append(at).Append('|').Append(F(rel)).Append('|').Append(UseProfile ? 1 : 0);
        kb.Append('|').Append(UseLean ? F(LeanPivot) + "/" + F(LeanLow) + "/" + F(MaxLean) : "-");      // (r1203 lean)
        foreach (Gun l in below) kb.Append('|').Append(l.mname).Append(l.key).Append(F(l.stk)).Append(F(l.rel)).Append(l.G == null ? "-" : "+");
        string key = kb.ToString(); if (key == g.stKey) return g.stVal;
        VISlingMath.Place p0 = PlaceFor(g, at); double s = 0, lean = 0, side = 0;
        VISlingData.GunMap mu = MapFor(g);
        // (r1203 hang) a gun hung off his shoulder beside another slides sideways, away from his spine, until its real shape
        // clears the gun under it (both flat on his back, side by side); it stands out on it only if it still cannot
        bool hang = p0.tilt > 90 && p0.tilt < 270 && UseProfile && mu != null;
        double sg = p0.c[0] < 0 ? -1 : 1;
        for (int k = 0; k <= (hang ? SideSteps : 0); k++)
        {
            VISlingMath.Place p = p0; if (k > 0) { p = p0.Copy(); p.c[0] += sg * 0.01 * k; }
            double ln, pu = PushOn(g, p, mu, rel, below, out ln);
            if (k == 0 || pu < s - 1e-4) { s = pu; lean = ln; side = sg * 0.01 * k; }
            if (pu <= 0.004) break;
        }
        g.stKey = key; g.stVal = Math.Max(0, s); g.stLean = lean; g.stSide = side;
        return g.stVal;
    }
    public int SideSteps = 6;      // (r1203 hang) cm a hung gun may slide sideways off the one beside it (an RPG by a rifle wanted 9: past his shoulder blade, so it stands out on it the rest)
    // (r1203 hang) StackOn's push for one try of the place: how far out the gun must sit on the guns under it
    double PushOn(Gun g, VISlingMath.Place p, VISlingData.GunMap mu, double rel, List<Gun> below, out double lean)
    {
        double s = 0; lean = 0;
        double[] Gu = VISlingMath.Orient(p), cu = VISlingMath.Centre(p, g.mn, g.mx, 0, Gap);      // its footprint (the push only moves it out)
        List<double[]> cells = new List<double[]>();
        foreach (Gun l in below)
        {
            VISlingData.GunMap ml = MapFor(l);
            if (!UseProfile || l.G == null || l.ctr == null || mu == null || ml == null) { s = Math.Max(s, l.stk + l.mx[1] - l.mn[1]); continue; }
            VISlingMath.UnderCells(Gu, cu, g.mn, g.mx, mu, l.G, l.ctr, l.mn, l.mx, ml, p.o, l.stk + 0.003 + rel - l.rel, cells);      // 3 mm between them; a gun resting deeper sits lower
        }
        if (cells.Count > 0)
        {
            double ln, push; VISlingMath.Rest(cells, Gu, cu, g.mn, g.mx, LeanPivot, LeanLow, UseLean ? MaxLean : 0, out ln, out push);
            if (push > s) { s = push; lean = ln; }
        }
        return s;
    }
    // its side map, if it is the model the map was made from (a mod's replacement has another box)
    VISlingData.GunMap MapFor(Gun g)
    {
        VISlingData.GunMap m = VISlingData.MapOf(g.mname, episode);
        if (m == null || Math.Abs(m.x0 - g.mn[0]) > 0.01 || Math.Abs(m.z0 - g.mn[2]) > 0.01 || Math.Abs(m.x0 + m.nx * m.step - g.mx[0]) > m.step + 0.01) return null;
        return m;
    }
    Gun GunAt(int place) { foreach (Gun g in guns.Values) if (g.place == place) return g; return null; }
    // the weapon actually in his hands (-1 = none): on a bike only an SMG / pistol drive-by, swimming none
    int CurrentInHand(Ped me)
    {
        int w = 0;
        try { GTA.Native.Pointer p = typeof(int); Function.Call("GET_CURRENT_CHAR_WEAPON", me, p); w = (int)p; } catch { return -1; }
        try
        {
            if (Function.Call<bool>("IS_CHAR_SWIMMING", me)) return -1;
            if (me.isInVehicle() && Function.Call<bool>("IS_CHAR_ON_ANY_BIKE", me))
            {
                bool aim = false; try { aim = Game.isGameKeyPressed(GameKey.Aim) || Function.Call<bool>("IS_CHAR_SHOOTING", me); } catch { }
                return aim ? w : -1;
            }
        }
        catch { }
        return w;
    }
    string HideReason(Ped me)
    {
        try
        {
            if (Function.Call<bool>("IS_SCREEN_FADED_OUT")) return "faded out";
            if (Function.Call<bool>("HAS_CUTSCENE_LOADED") && !Function.Call<bool>("HAS_CUTSCENE_FINISHED")) return "cutscene";
            if (!Function.Call<bool>("IS_CHAR_VISIBLE", me)) return "he is invisible";
            bool bike = false; try { bike = Function.Call<bool>("IS_CHAR_ON_ANY_BIKE", me); } catch { }
            if (me.isInVehicle())
            {
                if (bike) return HideOnBikes ? "on a bike" : "";
                return HideInCars ? "in a vehicle" : "";
            }
            if (HideInCars && Function.Call<bool>("IS_CHAR_GETTING_IN_TO_A_CAR", me))
            {
                // getting on a bike keeps them; into a car hides them at the door
                try
                {
                    GTA.Native.Pointer v = typeof(int); Function.Call("GET_CAR_CHAR_IS_USING", me, v); int vh = (int)v;
                    if (vh != 0) { GTA.Native.Pointer m = typeof(int); Function.Call("GET_CAR_MODEL", vh, m); if (Function.Call<bool>("IS_THIS_MODEL_A_BIKE", (int)m)) return HideOnBikes ? "getting on a bike" : ""; }
                }
                catch { }
                return "getting in a vehicle";
            }
        }
        catch (Exception ex) { return "check failed: " + ex.Message; }
        return "";
    }

    // ------------------------------------------------------------------ what he carries
    void Scan(Ped me)
    {
        Dictionary<int, int> now = new Dictionary<int, int>();      // slot -> type
        foreach (int slot in ScanSlots)
        {
            int t = 0, a0 = 0, a1 = 0;
            try
            {
                GTA.Native.Pointer pt = typeof(int), pa = typeof(int), pb = typeof(int);
                Function.Call("GET_CHAR_WEAPON_IN_SLOT", me, slot, pt, pa, pb); t = (int)pt; a0 = (int)pa; a1 = (int)pb;
            }
            catch { t = 0; }
            if (t <= 0) continue;
            bool has = true; try { has = Function.Call<bool>("HAS_CHAR_GOT_WEAPON", me, t); } catch { }
            if (!has || (a0 <= 0 && a1 <= 0)) continue;
            now[slot] = t;
        }
        // dropped, stored in a trunk, swapped
        List<int> gone = new List<int>();
        foreach (KeyValuePair<int, Gun> kv in guns) { int t; if (!now.TryGetValue(kv.Key, out t) || t != kv.Value.type) gone.Add(kv.Key); }
        foreach (int slot in gone) { Gun g = guns[slot]; Drop(g); guns.Remove(slot); Log("off his body: " + WName(g.type) + " (" + g.mname + ")"); }
        // new ones, in ScanSlots order (thin long guns first)
        foreach (int slot in ScanSlots)
        {
            int t; if (!now.TryGetValue(slot, out t) || guns.ContainsKey(slot)) continue;
            int wslot = slot; try { GTA.Native.Pointer ps = typeof(int); Function.Call("GET_WEAPONTYPE_SLOT", t, ps); wslot = (int)ps; } catch { }
            int cls = ClassOf(wslot); if (cls == CLS_NONE) continue;
            int model = 0; try { GTA.Native.Pointer pm = typeof(int); Function.Call("GET_WEAPONTYPE_MODEL", t, pm); model = (int)pm; } catch { }
            bool inImg = false; try { inImg = model != 0 && Function.Call<bool>("IS_MODEL_IN_CDIMAGE", model); } catch { }
            if (!inImg) { if (!noModelSaid.ContainsKey(t)) { noModelSaid[t] = true; Log(WName(t) + " (" + t + "): no model to show"); } continue; }
            Gun g = new Gun(); g.type = t; g.slot = slot; g.cls = cls; g.model = model; g.mname = ModelName(model);
            g.dims = GunSize(g);
            if (cls == CLS_SMG) g.place = SMG_PLACE;
            guns[slot] = g;
            Log("carried: " + WName(t) + " (type " + t + ", slot " + wslot + ", " + g.mname + ", " + F(g.mx[0] - g.mn[0]) + " m)" + (cls == CLS_SMG ? " -> " + places[SMG_PLACE].name : ""));
        }
        // ranks on the back whatever the pickup order: rifle, sniper, shotgun, RPG (the thin ones under the bulky ones).
        // (r1203 profile) by bulk first: thin (under 7 cm thick), medium (under 12 cm), bulky (the M249's ammo box, the AA12's
        // drum, the RPG) - a bulky gun under a thin one held the thin one far off his back
        List<int> backSlots = new List<int>();
        foreach (int slot in ScanSlots) { Gun g0; if (guns.TryGetValue(slot, out g0) && g0.cls != CLS_SMG) backSlots.Add(slot); }
        if (UseProfile)
        {
            List<int> byScan = new List<int>(backSlots);
            backSlots.Sort(delegate (int a, int b)
            {
                int ta = BulkTier(guns[a]), tb = BulkTier(guns[b]);
                return ta != tb ? ta.CompareTo(tb) : byScan.IndexOf(a).CompareTo(byScan.IndexOf(b));
            });
        }
        int rank = 0, hv = HeavyPlace >= 1 && HeavyPlace <= 3 ? HeavyPlace - 1 : -1; bool hvUsed = false;      // (heavy) the RPG's own place
        if (hv >= 0) foreach (int s0 in backSlots) if (guns[s0].cls == CLS_HEAVY) hvUsed = true;
        bool solo = hvUsed && backSlots.Count == 1, one = !hvUsed && backSlots.Count == 1;
        if (one != backSolo) { backSolo = one; fitPl.Clear(); foreach (int s0 in backSlots) guns[s0].key = ""; Log("back: " + (one ? "one long gun - across the middle of his back" : "several guns - shoulder places")); }      // (1.2.4) the RPG alone takes the middle of his back, not the stack's top slot
        if (solo != heavySolo) { heavySolo = solo; fitPl.Clear(); foreach (int s0 in backSlots) guns[s0].key = ""; Log("back: RPG " + (solo ? "alone - the middle of his back" : "with other guns - the top of the stack")); }
        foreach (int slot in backSlots)
        {
            Gun g = guns[slot];
            int pl;
            if (hvUsed && hv >= 0 && g.cls == CLS_HEAVY) { pl = hv; hv = -2; }
            else { if (hvUsed && rank < BackOrder.Length && BackOrder[rank] == HeavyPlace - 1) rank++; pl = rank < BackOrder.Length ? BackOrder[rank] : -1; rank++; }
            if (g.place != pl) { g.place = pl; g.key = ""; Log("back rank: " + WName(g.type) + " -> " + (pl >= 0 ? places[pl].name : "no place left")); }
        }
    }

    static int BulkTier(Gun g) { double w = g.mx[1] - g.mn[1]; return w < 0.07 ? 0 : w < 0.12 ? 1 : 2; }      // (r1203 profile)

    // ------------------------------------------------------------------ the objects
    double[] BoneR(int bone, out double[] pos)
    {
        VISlingData.BoneBind b; double[] m, p;
        bool hasB = VISlingData.Bind.TryGetValue(bone, out b), hasM = measFrame.TryGetValue(bone, out m);
        if (!measPos.TryGetValue(bone, out p)) p = null;
        if (hasB)
        {
            pos = b.p;
            // the attach frame is not the bone's own: use what was measured. (r1203) a turn about the vertical is his pose (idle
            // ~37 deg): it no longer counts - that mix put every gun 37 deg round his body, off his back ("flying")
            if (hasM && VISlingMath.PoseFreeAng(b.r, m) > FrameTolerance) return m;
            return b.r;
        }
        pos = p ?? new double[3];
        return hasM ? m : VISlingMath.I();
    }
    void Show(Ped me, Gun g, bool want, double now, double stackOut, int at, double rel, bool vis)
    {
        if (g.place < 0 || at < 0) return;
        if (!want)
        {
            if (g.obj != null && g.shown) { try { g.obj.Visible = false; } catch { } g.shown = false; }
            StrapHide(g);
            return;
        }
        VISlingMath.Place p = PlaceFor(g, at); g.at = at;
        double surf = p.surf < 0 ? backSurf - rel : p.surf; g.rel = p.surf < 0 ? rel : 0;      // (r1203) rel: the gun rests on him by its shape
        double lean = p.stack && stackOut > 0 ? g.stLean : 0;      // (r1203 lean)
        double side = p.stack ? g.stSide : 0;      // (r1203 hang)
        string key = order + sign + offMode + "|" + F(surf) + "|" + F(p.stack ? stackOut : 0) + "|" + at + "|" + p.GetHashCode() + "|" + F(lean) + "|" + F(side);
        if (g.obj == null || !g.obj.Exists())
        {
            g.obj = null;
            if (now < g.retryAt) return;
            if (!Make(g, now)) return;
            g.key = "";
        }
        if (g.key != key) { g.stk = p.stack ? stackOut : 0; VISlingMath.Place pa = p; if (lean != 0 || side != 0) { pa = p.Copy(); pa.lean = lean; pa.c[0] += side; } Attach(me, g, pa, surf, g.stk); g.key = key; }
        if (!vis) { if (g.shown) { try { g.obj.Visible = false; } catch { } g.shown = false; } StrapHide(g); return; }      // (r1203 draw) in his hand: it hangs here unseen
        if (!g.shown) { try { g.obj.Visible = true; } catch { } g.shown = true; }
        StrapShow(me, g, now);
        Move(me, g);      // (r1203 band)
    }

    // ------------------------------------------------------------------ straps (r1203)
    bool StrapReady(double now)
    {
        if (strapState == 0)
        {
            bool inImg = false; try { inImg = strapModel != 0 && Function.Call<bool>("IS_MODEL_IN_CDIMAGE", strapModel); } catch { }
            strapState = inImg ? 1 : -1;
            Log(inImg ? "straps: the piece model is in the game" : "straps: no piece model (cj_r_icon_flag) in the game - update\\VISling\\VISling.img missing? No straps");
        }
        if (strapState < 0) return false;
        try
        {
            if (Function.Call<bool>("HAS_MODEL_LOADED", strapModel)) { strapLoadAt = -1; return StrapSizeOk(); }
            Function.Call("REQUEST_MODEL", strapModel);
            if (strapLoadAt < 0) strapLoadAt = now; else if (now - strapLoadAt > 10 && !strapSlow) { strapSlow = true; Log("straps: the piece model did not load in 10 s"); }
        }
        catch { }
        return false;
    }
    // (1209, Nexus B20 safinkamal 12-05: the SMG's strap was 81 copies of cj_r_icon_flag - "giant 4 m race flags round Niko",
    // a black screen and 23 fps.) The piece model is the base game's race flag, which update\VISling\VISling.img replaces
    // with a 4 cm strap piece. IS_MODEL_IN_CDIMAGE is true for the flag too, so without VISling.img (not installed, or Fusion
    // Fix's update folder not read) every piece was a flag. Once loaded, the model's own size is asked: anything over 0.3 m
    // is the flag - no straps at all, logged, and one line on screen. If the game gives no size, the file is looked for.
    bool StrapSizeOk()
    {
        if (strapState == 2) return true;
        if (strapState != 1) return false;
        double big = -1;
        // SHDN's Model.GetDimensions first: VITrunk found the GET_MODEL_DIMENSIONS + Pointer path giving nothing (patch_trunk_dims)
        try { Vector3 mn = new Vector3(), mx = new Vector3(); new Model(strapModel).GetDimensions(ref mn, ref mx); big = Math.Max(mx.X - mn.X, Math.Max(mx.Y - mn.Y, mx.Z - mn.Z)); } catch { big = -1; }
        if (!(big > 0.0001))
        {
            try
            {
                GTA.Native.Pointer a = typeof(Vector3), b = typeof(Vector3); Function.Call("GET_MODEL_DIMENSIONS", strapModel, a, b);
                Vector3 mn = (Vector3)a, mx = (Vector3)b;
                big = Math.Max(mx.X - mn.X, Math.Max(mx.Y - mn.Y, mx.Z - mn.Z));
            }
            catch { big = -1; }
        }
        string img = Path.Combine(dir, @"update\VISling\VISling.img"); bool file = false; try { file = File.Exists(img); } catch { }
        bool flag;
        // (1209b) the size the game gives is the IDE's box (icons.ide: CJ_R_ICON_FLAG +-4.379 m = 8.758 m) whichever drawable
        // streamed in, so it can never tell the piece from the flag (w1623: straps off with VISling.img loaded). The img's other
        // half can: its draw clips (visling@draw) load only if VISling.img is mounted - and then its cj_r_icon_flag.wdr is too.
        if (!strapFake && HaveAnims(DrawDict)) flag = false;
        else { if (strapImgAt == 0) strapImgAt = Environment.TickCount; if (unchecked(Environment.TickCount - strapImgAt) < 10000) return false; flag = true; }
        if (!flag) { strapState = 2; Log("straps: VISling.img is mounted (its visling@draw clips loaded) - the strap piece replaces the flag (the game's size, " + (big > 0 ? F(big) + " m" : "none") + ", is the IDE's box)" + (file ? "" : " - from another update folder")); return true; }
        strapState = -2;
        Log("straps: VISling.img is not mounted (visling@draw did not load in 10 s" + (strapFake ? ", test" : "") + "): cj_r_icon_flag is the game's own race flag - no straps. update\\VISling\\VISling.img " + (file ? "is there but was not loaded (Fusion Fix's update folder not read?)" : "is missing"));
        try { Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED", strapModel); } catch { }
        try { Function.Call("PRINT_STRING_WITH_LITERAL_STRING_NOW", "STRING", file ? "VISling: update\\VISling\\VISling.img did not load (Fusion Fix's update folder) - guns show without straps." : "VISling: update\\VISling\\VISling.img is missing - reinstall it next to GTAIV.exe. Guns show without straps.", 10000, 1); } catch { }
        return false;
    }
    List<VISlingStrap.Piece> StrapPieces(Gun g)
    {
        int ep = episode < 0 ? 0 : Math.Min(episode, 2); double[] C; List<double[]> path;
        if (g.at == SMG_PLACE)
        {
            SortedList<double, double[][]> rl;
            if (!VISlingStrap.Rings.TryGetValue(ep + "|" + curLowr, out rl) && !VISlingStrap.Rings.TryGetValue(ep + "|0", out rl)) return null;
            double[][] box = VISlingStrap.Box(g.G, g.ctr, g.mn, g.mx);
            double top = -9, bot = 9; foreach (double[] c in box) { top = Math.Max(top, c[2]); bot = Math.Min(bot, c[2]); }
            double h = top - bot;
            double z1 = Math.Min(-0.16, top - 0.25 * h), z2 = Math.Max(SmgStrapLowMin, Math.Min(z1 - 0.09, top - SmgStrapLow * h));      // (1.2.4) the lower band on the firm thigh, not by the knee
            List<VISlingStrap.Piece> all = new List<VISlingStrap.Piece>();
            foreach (double z in new double[] { z1, z2 })
            {
                double[][] th = VISlingStrap.RingAt(rl, z); if (th == null) continue;
                if (SmgStrapGrow > 0)      // (1.2.4) round his trousers as they sit in game, not inside them
                {
                    double cx = 0, cy = 0; foreach (double[] q in th) { cx += q[0]; cy += q[1]; } cx /= th.Length; cy /= th.Length;
                    double[][] gr = new double[th.Length][];
                    for (int i = 0; i < th.Length; i++) { double dx = th[i][0] - cx, dy = th[i][1] - cy, dl = Math.Sqrt(dx * dx + dy * dy); gr[i] = dl < 1e-6 ? th[i] : new double[] { th[i][0] + dx / dl * SmgStrapGrow, th[i][1] + dy / dl * SmgStrapGrow }; }
                    th = gr;
                }
                VISlingData.GunMap gm = UseProfile ? MapFor(g) : null;      // (r1203 profile) round its real shape there
                List<double[]> shape = gm == null ? null : VISlingStrap.GunSection(gm, g.G, g.ctr, g.mn, g.mx, z, 0.019 + gm.step, gm.bore - 0.04, gm.bore + 0.04);
                if (gm != null && shape.Count < 3) shape = VISlingStrap.GunSection(gm, g.G, g.ctr, g.mn, g.mx, z, 0.019 + gm.step, -9, 9);      // nothing round the bore there: all of it
                path = VISlingStrap.RingPath(th, z, box, shape != null && shape.Count >= 3 ? shape : null, out C);
                all.AddRange(VISlingStrap.Lay(path, true, C));
            }
            return all;
        }
        if (g.at < 0 || g.at > 2) return null;      // Back4 (across the small of the back): no sling
        string side = g.at == 0 ? "T" : g.at == 1 ? "S" : "L";      // (r1203 hang) Back1 round his right shoulder and under the arm (GTA 6), Back2 the same on the left, Back3 across his chest
        double[][] loop;
        if (!VISlingStrap.Back.TryGetValue(ep + "|" + curUppr + "|" + side, out loop) && !VISlingStrap.Back.TryGetValue(ep + "|0|" + side, out loop)) return null;
        path = side == "S" || side == "T" ? VISlingStrap.ShoulderPath(loop, 0.004, g.G, g.ctr, g.mn, g.mx, UseProfile ? MapFor(g) : null, out C)      // (r1203 V, hang)
                           : VISlingStrap.BackPath(loop, g.at == 1 ? 0.004 : g.at == 2 ? 0.008 : 0, g.G, g.ctr, g.mn, g.mx, UseProfile ? MapFor(g) : null, out C);
        return path == null ? null : VISlingStrap.Lay(path, false, C);
    }
    void StrapShow(Ped me, Gun g, double now)
    {
        if (reserveObjects) return;
        if (Straps && g.at != SMG_PLACE && !BackStraps) { if (g.sp.Count > 0 || g.spWant != null) StrapDrop(g); return; }      // (sl48) no sling on the back
        if (!Straps || g.G == null || !StrapReady(now)) { StrapHide(g); return; }
        string key = g.key + "|" + (g.at == SMG_PLACE ? "l" + curLowr : "u" + curUppr);
        if (key != g.spKey)
        {
            g.spKey = key; g.spAttached = false; g.spWant = StrapPieces(g);
            if (g.spWant != null && g.spWant.Count > MaxStrapPieces)
            {
                // (1209 B20) never more than MaxStrapPieces objects for one strap: evenly thinned (the pieces overlap, so it stays whole)
                List<VISlingStrap.Piece> thin = new List<VISlingStrap.Piece>(); int n0 = g.spWant.Count;
                for (int i = 0; i < MaxStrapPieces; i++) thin.Add(g.spWant[(int)((long)i * n0 / MaxStrapPieces)]);
                g.spWant = thin; Log("strap of " + WName(g.type) + ": " + n0 + " pieces is over MaxStrapPieces " + MaxStrapPieces + " - thinned to " + thin.Count);
            }
            Log("strap of " + WName(g.type) + " on " + places[g.at].name + ": " + (g.spWant == null ? "none (no outline)" : g.spWant.Count + " pieces") + (g.at == SMG_PLACE ? " (lowr_" + curLowr.ToString("000") + ")" : " (uppr_" + curUppr.ToString("000") + ")"));
        }
        int want = g.spWant == null ? 0 : g.spWant.Count;
        // each check is a game call: ~80 pieces a strap made it 3 ms a frame. Twice a second is plenty.
        bool look = g.sp.Count != want || !g.spAttached || now >= g.spLook;
        if (look) g.spLook = now + 0.5;
        for (int i = look ? g.sp.Count - 1 : -1; i >= 0; i--) { bool ok = false; try { ok = g.sp[i] != null && g.sp[i].Exists(); } catch { } if (!ok) { g.sp.RemoveAt(i); g.spAttached = false; } }
        while (g.sp.Count > want) { GTA.Object o = g.sp[g.sp.Count - 1]; g.sp.RemoveAt(g.sp.Count - 1); DelObj(o); }
        if (want == 0) return;
        int made = 0;
        while (g.sp.Count < want && made < 12)      // a few a frame
        {
            GTA.Object o = null; Vector3 at = me.Position + new Vector3(0f, 0f, -8f);
            try { o = World.CreateObject(new Model(strapModel), at); } catch { }
            if (o == null || !o.Exists()) { strapFails++; if (strapFails == 1 || strapFails % 100 == 0) Log("straps: no object (" + strapFails + ")"); return; }
            try { o.Collision = false; } catch { }
            try { Function.Call("SET_OBJECT_COLLISION", o, false); } catch { }
            try { o.Visible = false; } catch { }
            g.sp.Add(o); made++; g.spAttached = false; g.spShown = false;
        }
        if (g.sp.Count < want) return;
        if (!g.spAttached)
        {
            int bone = places[g.at].bone; double[] bp; double[] br = BoneR(bone, out bp);
            for (int i = 0; i < want; i++)
            {
                VISlingStrap.Piece pc = g.spWant[i];
                double[] L = VISlingMath.Mul(VISlingMath.Tr(br), pc.G);
                double[] d = VISlingMath.Sub(pc.p, bp), off = VISlingMath.MulV(VISlingMath.Tr(br), d);
                if (offMode == 1) off = d; else if (offMode == 2) off = VISlingMath.MulV(VISlingMath.Tr(L), off);
                double[] r = VISlingMath.Decompose(order, sign, L);
                try { Function.Call("DETACH_OBJECT", g.sp[i], false); } catch { }
                try { Function.Call("ATTACH_OBJECT_TO_PED", g.sp[i], me, bone, (float)off[0], (float)off[1], (float)off[2], (float)r[0], (float)r[1], (float)r[2], 0); } catch { }
                pc.lp = pc.p; pc.lG = pc.G;      // (r1203 band)
            }
            g.spAttached = true; g.spShown = false; SaveObjs();
        }
        if (!g.spShown) { foreach (GTA.Object o in g.sp) { try { o.Visible = true; } catch { } } g.spShown = true; }
        StrapMove(me, g);      // (r1203 band)
    }
    void StrapHide(Gun g)
    {
        if (!g.spShown) return;
        foreach (GTA.Object o in g.sp) { try { o.Visible = false; } catch { } }
        g.spShown = false;
    }
    void StrapDrop(Gun g)
    {
        foreach (GTA.Object o in g.sp) DelObj(o);
        g.sp.Clear(); g.spWant = null; g.spKey = ""; g.spShown = false; g.spAttached = false;
    }
    static void DelObj(GTA.Object o)
    {
        try { if (o != null && o.Exists()) { Function.Call("DETACH_OBJECT", o, false); o.Delete(); } } catch { }
    }
    bool Make(Gun g, double now)
    {
        try
        {
            if (!Function.Call<bool>("HAS_MODEL_LOADED", g.model))
            {
                if (g.loadAt < 0) g.loadAt = now;
                Function.Call("REQUEST_MODEL", g.model);
                if (now - g.loadAt > 8) { g.loadAt = -1; g.retryAt = now + 5; Log(g.mname + ": the model did not load in 8 s - again in 5 s"); }
                return false;
            }
            g.loadAt = -1;
            Vector3 at = lastPed.Position + new Vector3(0f, 0f, -8f);
            GTA.Object o = null;
            try { o = World.CreateObject(new Model(g.model), at); } catch (Exception ex) { Log(g.mname + ": CreateObject " + ex.Message); }
            if (o == null || !o.Exists())
            {
                try { GTA.Native.Pointer po = typeof(GTA.Object); Function.Call("CREATE_OBJECT", g.model, at.X, at.Y, at.Z, po, true); o = po; } catch (Exception ex) { Log(g.mname + ": CREATE_OBJECT " + ex.Message); }
            }
            if (o == null || !o.Exists())
            {
                g.fails++; g.retryAt = now + Math.Min(60, 3 * g.fails); Log(g.mname + ": no object (" + g.fails + ")"); return false;
            }
            try { o.Collision = false; } catch { }
            try { Function.Call("SET_OBJECT_COLLISION", o, false); } catch { }
            try { o.Visible = false; } catch { }
            try { Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED", g.model); } catch { }
            g.obj = o; g.shown = false; g.fails = 0;
            SaveObjs();
            return true;
        }
        catch (Exception ex) { Log(g.mname + ": " + ex.Message); g.retryAt = now + 5; return false; }
    }
    void Attach(Ped me, Gun g, VISlingMath.Place p, double surf, double stackOut)
    {
        double[] bp; double[] br = BoneR(p.bone, out bp);
        double[] off, L, G, ctr;
        VISlingMath.Solve(p, bp, br, g.mn, g.mx, surf, stackOut, Gap, offMode, out off, out L, out G, out ctr);
        g.G = G; g.ctr = ctr; g.spKey = "";      // (r1203 straps) the sling follows
        g.mvG = G; g.mvCtr = ctr; g.piv = null;      // (r1203 band) it swings about its high swivel (the guns on his upper back)
        if (p.bone == 13985 && g.at >= 0 && g.at <= 2)
        {
            VISlingData.GunMap gm = UseProfile ? MapFor(g) : null;
            double[] s1 = VISlingStrap.Swivel(G, ctr, g.mn, g.mx, VISlingStrap.FrontSwivel, gm), s2 = VISlingStrap.Swivel(G, ctr, g.mn, g.mx, VISlingStrap.RearSwivel, gm);
            g.piv = s1[2] >= s2[2] ? s1 : s2;
        }
        double[] r = VISlingMath.Decompose(order, sign, L);
        try { Function.Call("DETACH_OBJECT", g.obj, false); } catch { }
        try
        {
            Function.Call("ATTACH_OBJECT_TO_PED", g.obj, me, p.bone, (float)off[0], (float)off[1], (float)off[2], (float)r[0], (float)r[1], (float)r[2], 0);
            Log("on " + p.name + ": " + WName(g.type) + " (" + g.mname + ") bone " + p.bone + " offset " + V(off) + " rot " + V(r) + " | centre " + V(ctr) + " barrel " + V(VISlingMath.Col(G, 0)) + " surface " + F(surf) + (stackOut > 0 ? " stack " + F(stackOut) : ""));
        }
        catch (Exception ex) { Log("attach " + g.mname + ": " + ex.Message); }
    }
    void Drop(Gun g)
    {
        StrapDrop(g);
        if (g.obj != null) { try { if (g.obj.Exists()) { Function.Call("DETACH_OBJECT", g.obj, false); g.obj.Delete(); } } catch { } g.obj = null; }
        g.shown = false; g.key = "";
        SaveObjs();
    }
    void DropAll(string why)
    {
        DrawReset();      // (r1203 draw)
        foreach (Gun g in guns.Values) Drop(g);
        guns.Clear(); Log("all off (" + why + ")");
    }
    // our objects' handles, so a script reload can take back what the last run left on him
    void SaveObjs()
    {
        try
        {
            List<string> l = new List<string>();
            foreach (Gun g in guns.Values) if (g.obj != null) { try { l.Add(((GTA.@base.iHandleObject)g.obj).Handle + " " + g.model); } catch { } }
            foreach (Gun g in guns.Values) foreach (GTA.Object o in g.sp) { try { l.Add(((GTA.@base.iHandleObject)o).Handle + " " + strapModel); } catch { } }      // (r1203 straps)
            if (calObj != null) { try { l.Add(((GTA.@base.iHandleObject)calObj).Handle + " " + calModel); } catch { } }
            File.WriteAllLines(objFile, l.ToArray());
        }
        catch { }
    }
    void CleanLeftovers(Ped me)
    {
        try
        {
            if (!File.Exists(objFile)) return;
            int n = 0;
            Dictionary<int, Dictionary<int, bool>> byModel = new Dictionary<int, Dictionary<int, bool>>();      // (r1203 straps) one search per model
            foreach (string raw in File.ReadAllLines(objFile))
            {
                string[] a = raw.Trim().Split(' '); int h, m; if (a.Length < 2 || !int.TryParse(a[0], out h) || !int.TryParse(a[1], out m)) continue;
                Dictionary<int, bool> hs; if (!byModel.TryGetValue(m, out hs)) { hs = new Dictionary<int, bool>(); byModel[m] = hs; }
                hs[h] = true;
            }
            foreach (KeyValuePair<int, Dictionary<int, bool>> kv in byModel)
            {
                try
                {
                    foreach (GTA.Object o in World.GetAllObjects(new Model(kv.Key)))
                    {
                        if (o == null || !o.Exists() || !kv.Value.ContainsKey(((GTA.@base.iHandleObject)o).Handle)) continue;
                        bool mine = true; foreach (Gun g in guns.Values) { if (g.obj != null && g.obj == o) mine = false; foreach (GTA.Object so in g.sp) if (so == o) mine = false; }
                        if (!mine || calObj != null && calObj == o) continue;
                        if (o.isAttachedSomewhere && (o.Position - me.Position).Length() < 3f) { Function.Call("DETACH_OBJECT", o, false); o.Delete(); n++; }
                    }
                }
                catch { }
            }
            if (n > 0) Log("took back " + n + " object(s) the last run left on him");
            SaveObjs();
        }
        catch (Exception ex) { Log("leftovers: " + ex.Message); }
    }

    // ------------------------------------------------------------------ (r1203 band) his body under the slings, every frame
    // Spine3, neck and both clavicles are rigid together: their live positions give his upper back's frame (Rw: bind body
    // frame -> world). In it, how far each shoulder joint and each hip joint is from its bind place = skD (clamped 8 cm).
    static readonly int[] SkBones = { 13985, 1204, 1216, 1223, 1217, 1224, 418, 423 };
    static readonly double[][] SkBind = {
        new double[] { 0, -0.0225, 0.2759 }, new double[] { 0, 0.0096, 0.5166 }, new double[] { -0.042, -0.0173, 0.4536 }, new double[] { 0.042, -0.0173, 0.4536 },
        new double[] { -0.1938, -0.0011, 0.453 }, new double[] { 0.1938, -0.0011, 0.453 }, new double[] { -0.1285, 0.0227, -0.0599 }, new double[] { 0.1285, 0.0227, -0.0599 } };
    bool UseSkin = true, UseSway = false; double SkinScale = 1.0, SwayScale = 1.0;      // (heavy) no swing by default: glued to his back
    int HeavyPlace = 3;      // (heavy) the RPG's back place (1-3; 0 = by rank)
    bool heavySolo = false, backSolo = false; double SoloX = 0.01, SoloDrop = -0.02, SoloTilt = 148; double HeavySoloX = 0.0, HeavySoloDrop = -0.06, HeavySoloTilt = -45;      // (1.2.4) the RPG alone on his back: centred, lower, steeper diagonal
    double HeavyDrop = -0.09;      // (heavy2) metres the RPG sits lower than Back3's centre (its bell on his hip, sling\rpg_back3_fit.py)
    bool StrapDetach = true; int MaxMoves = 24;      // (r1203 band b) detach before each re-attach (A/B test) | strap pieces moved a frame at most (largest first)
    double[] skRw, skTw;      // (r1203 band b) his upper back now: bind body frame -> world
    const double SkinNear = 0.08, SkinFar = 0.20, SkinMax = 0.08;
    const double MaxOut = 4.5 * Math.PI / 180, MaxSide = 4.0 * Math.PI / 180, MaxBob = 0.012, Arm = 0.35;
    readonly double[][] skD = { new double[3], new double[3], new double[3], new double[3] };
    bool skOk, swOn, skSaid; int skBad; double skT = -1, skYaw, skYawR, skYawA, skRes;
    double swO, swOv, swS, swSv, swB, swBv;
    double[] skP, skV, skA = new double[3];
    long pfTicks, pfMax; int pfFrames, pfGun, pfStrap, pfCapped, backShown; double pfAt = -1;

    static double[] Cr(double[] a, double[] b) { return new double[] { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; }
    static double Dt3(double[] a, double[] b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    static double SmoothStep(double e0, double e1, double x) { double t = Math.Max(0, Math.Min(1, (x - e0) / (e1 - e0))); return t * t * (3 - 2 * t); }
    static double[] Frame4(double[] s3, double[] neck, double[] lc, double[] rc)
    {
        double[] e1 = VISlingMath.Norm(VISlingMath.Sub(neck, s3)), e2 = VISlingMath.Sub(lc, rc);
        e2 = VISlingMath.Norm(VISlingMath.Sub(e2, VISlingMath.Scale(e1, Dt3(e2, e1))));
        if (VISlingMath.Len(e1) < 0.5 || VISlingMath.Len(e2) < 0.5) return null;
        return VISlingMath.Cols(e1, e2, Cr(e1, e2));
    }
    void SwayReset() { swO = swOv = swS = swSv = swB = swBv = 0; skV = null; skA = new double[3]; skYawR = skYawA = 0; }
    void SkinTick(Ped me, double now)
    {
        long t0 = sw.ElapsedTicks;
        if (pfAt < 0) pfAt = now;
        if (now - pfAt >= 10 && pfFrames > 0)
        {
            double ms = 1000.0 / Stopwatch.Frequency;
            if (Disk.Tests) Log("band: " + pfFrames + " frames, " + F(pfTicks * ms / pfFrames) + " ms a frame (max " + F(pfMax * ms) + "), moved " + F((double)pfGun / pfFrames) + " guns + " + F((double)pfStrap / pfFrames) + " strap pieces a frame (capped " + pfCapped + "x) | skin " + (skOk ? "on" : "off") + " (fit " + F(skRes) + " m) shoulders " + V(skD[0]) + " / " + V(skD[1]) + " hips " + V(skD[2]) + " / " + V(skD[3]) + " | sway out " + F(swO * 180 / Math.PI) + " side " + F(swS * 180 / Math.PI) + " bob " + F(swB));
            pfAt = now; pfTicks = pfMax = 0; pfFrames = pfGun = pfStrap = pfCapped = 0;
        }
        skOk = false; swOn = false;
        bool back = false; backShown = 0; foreach (Gun g in guns.Values) if (g.shown && g.piv != null) { back = true; backShown++; }
        if (!back || (!UseSkin && !UseSway)) { skT = -1; SwayReset(); return; }
        double[][] P = new double[8][];
        try { for (int i = 0; i < 8; i++) P[i] = D3(me.GetBonePosition((Bone)SkBones[i])); } catch { return; }
        double[] Fl = Frame4(P[0], P[1], P[2], P[3]), Fb = Frame4(SkBind[0], SkBind[1], SkBind[2], SkBind[3]);
        double[] Rw = null;
        if (Fl != null)
        {
            Rw = VISlingMath.Mul(Fl, VISlingMath.Tr(Fb));
            double[] cl = new double[3], cb = new double[3];
            for (int i = 0; i < 4; i++) { cl = VISlingMath.Add(cl, VISlingMath.Scale(P[i], 0.25)); cb = VISlingMath.Add(cb, VISlingMath.Scale(SkBind[i], 0.25)); }
            double[] t = VISlingMath.Sub(cl, VISlingMath.MulV(Rw, cb));
            skRes = 0; for (int i = 0; i < 4; i++) skRes = Math.Max(skRes, VISlingMath.Len(VISlingMath.Sub(VISlingMath.Add(VISlingMath.MulV(Rw, SkBind[i]), t), P[i])));
            skRw = null; skTw = null;
            if (skRes > 0.03) { if (skBad++ % 600 == 0) Log("band: his bones do not fit the bind pose (" + F(skRes) + " m off) - the straps stay as laid"); Rw = null; }
            else
            {
                double[] RwT = VISlingMath.Tr(Rw);
                for (int j = 0; j < 4; j++)
                {
                    double[] d = VISlingMath.Scale(VISlingMath.Sub(VISlingMath.MulV(RwT, VISlingMath.Sub(P[4 + j], t)), SkBind[4 + j]), SkinScale);
                    double dl = VISlingMath.Len(d); if (dl > SkinMax) d = VISlingMath.Scale(d, SkinMax / dl);
                    skD[j] = d;
                }
                skOk = UseSkin; skRw = Rw; skTw = t;
                if (!skSaid) { skSaid = true; Log("band: his body found (fit " + F(skRes) + " m): shoulders " + V(skD[0]) + " / " + V(skD[1]) + ", hips " + V(skD[2]) + " / " + V(skD[3]) + " from the bind pose"); }
            }
        }
        // the swing: his upper back's acceleration (bind body frame) and turn
        double dt = skT < 0 ? 0 : now - skT; skT = now;
        double hd = me.Heading;
        if (dt <= 0 || dt > 0.25 || skP == null || VISlingMath.Len(VISlingMath.Sub(P[0], skP)) > 1.0) { SwayReset(); skP = P[0]; skYaw = hd; swOn = UseSway; pfTicks += sw.ElapsedTicks - t0; return; }
        double[] v = VISlingMath.Scale(VISlingMath.Sub(P[0], skP), 1 / dt); skP = P[0];
        if (skV == null) skV = v;
        else
        {
            double[] vN = VISlingMath.Add(skV, VISlingMath.Scale(VISlingMath.Sub(v, skV), 0.5));
            double[] a = VISlingMath.Scale(VISlingMath.Sub(vN, skV), 1 / dt);
            skA = VISlingMath.Add(skA, VISlingMath.Scale(VISlingMath.Sub(a, skA), 0.5)); skV = vN;
            double al = VISlingMath.Len(skA); if (al > 25) skA = VISlingMath.Scale(skA, 25 / al);
        }
        double yr = HeadDiff(hd, skYaw) / dt * Math.PI / 180; skYaw = hd;
        double yrN = skYawR + 0.5 * (yr - skYawR), ya = (yrN - skYawR) / dt; skYawR = Math.Max(-12, Math.Min(12, yrN)); skYawA += 0.5 * (Math.Max(-60, Math.Min(60, ya)) - skYawA);
        double[] aB = Rw != null ? VISlingMath.MulV(VISlingMath.Tr(Rw), skA) : VISlingMath.MulV(VISlingMath.Tr(VISlingMath.RotZ(hd)), skA);
        SwayStep(aB, dt);
        swOn = UseSway;
        long el = sw.ElapsedTicks - t0; pfTicks += el;
    }
    // one damped spring set for the back: out (2.3 Hz, never into him), side (1.7 Hz), bob along his spine (3 Hz)
    void SwayStep(double[] aB, double dt)
    {
        double wo = 2 * Math.PI * 2.3, ws = 2 * Math.PI * 1.7, wb = 2 * Math.PI * 3.0;
        double dO = (aB[1] + skYawR * skYawR * 0.2) / Arm, dS = (-aB[0] - skYawA * 0.2) / Arm, dB = -aB[2];
        int n = Math.Max(1, (int)Math.Ceiling(dt * 240)); double h = dt / n;
        for (int i = 0; i < n; i++)
        {
            swOv += (dO - wo * wo * swO - 2 * 0.25 * wo * swOv) * h; swO += swOv * h;
            if (swO < 0) { swO = 0; if (swOv < 0) swOv = -0.3 * swOv; }
            if (swO > MaxOut) { swO = MaxOut; if (swOv > 0) swOv = 0; }
            swSv += (dS - ws * ws * swS - 2 * 0.22 * ws * swSv) * h; swS += swSv * h;
            if (Math.Abs(swS) > MaxSide) { swS = Math.Sign(swS) * MaxSide; swSv = 0; }
            swBv += (dB - wb * wb * swB - 2 * 0.35 * wb * swBv) * h; swB += swBv * h;
            if (Math.Abs(swB) > MaxBob) { swB = Math.Sign(swB) * MaxBob; swBv = 0; }
        }
    }
    // a strap point's weights on the two shoulders and two hips (by its distance to them in the bind pose)
    static double[] SkinW(double[] x)
    {
        double[] w = new double[4]; double s = 0;
        for (int j = 0; j < 4; j++) { w[j] = 1 - SmoothStep(SkinNear, SkinFar, VISlingMath.Len(VISlingMath.Sub(x, SkBind[4 + j]))); s += w[j]; }
        if (s > 1) for (int j = 0; j < 4; j++) w[j] /= s;
        return w;
    }
    double[] SkinAt(double[] x, double[] w)
    {
        if (!skOk) return x;
        if (w == null) w = SkinW(x);
        double[] o = x; for (int j = 0; j < 4; j++) if (w[j] > 0) o = VISlingMath.Add(o, VISlingMath.Scale(skD[j], w[j]));
        return o;
    }
    // a back gun's move now: x -> piv + T + Rm (x - piv)
    void MotionOf(Gun g, out double[] Rm, out double[] T)
    {
        Rm = VISlingMath.I(); T = new double[3];
        if (g.piv == null) return;
        if (swOn)
        {
            double[] d = VISlingMath.Sub(g.ctr, g.piv);
            if (VISlingMath.Len(d) > 0.05)
            {
                double[] axO = VISlingMath.Norm(Cr(d, new double[] { 0, -1, 0 })), axS = VISlingMath.Norm(Cr(d, new double[] { 1, 0, 0 }));
                if (VISlingMath.Len(axO) > 0.5 && VISlingMath.Len(axS) > 0.5)
                    Rm = VISlingMath.Mul(VISlingMath.Axis(axS, swS * SwayScale * 180 / Math.PI), VISlingMath.Axis(axO, swO * SwayScale * 180 / Math.PI));
            }
            T[2] += swB * SwayScale;
        }
        if (skOk) { double[] dp = VISlingMath.Sub(SkinAt(g.piv, null), g.piv); T[0] += 0.8 * dp[0]; T[2] += 0.8 * dp[2]; }      // in the plane of his back
    }
    static double[] Moved(double[] x, double[] piv, double[] Rm, double[] T) { return VISlingMath.Add(VISlingMath.Add(piv, T), VISlingMath.MulV(Rm, VISlingMath.Sub(x, piv))); }
    void Move(Ped me, Gun g)
    {
        if (g.obj == null || !g.shown || g.piv == null || g.G == null || g.mvG == null || g.at < 0 || g.at > 2) return;
        long t0 = sw.ElapsedTicks;
        double[] Rm, T; MotionOf(g, out Rm, out T);
        double[] G2 = VISlingMath.Mul(Rm, g.G), c2 = Moved(g.ctr, g.piv, Rm, T);
        if (VISlingMath.Len(VISlingMath.Sub(c2, g.mvCtr)) < 0.0008 && VISlingMath.AngDeg(G2, g.mvG) < 0.25) { pfTicks += sw.ElapsedTicks - t0; return; }
        int bone = places[g.at].bone; double[] bp; double[] br = BoneR(bone, out bp);
        double[] cm = { (g.mn[0] + g.mx[0]) / 2, (g.mn[1] + g.mx[1]) / 2, (g.mn[2] + g.mx[2]) / 2 };
        double[] d = VISlingMath.Sub(VISlingMath.Sub(c2, VISlingMath.MulV(G2, cm)), bp);
        double[] L = VISlingMath.Mul(VISlingMath.Tr(br), G2), off = VISlingMath.MulV(VISlingMath.Tr(br), d);
        if (offMode == 1) off = d; else if (offMode == 2) off = VISlingMath.MulV(VISlingMath.Tr(L), off);
        double[] r = VISlingMath.Decompose(order, sign, L);
        try { Function.Call("DETACH_OBJECT", g.obj, false); } catch { }
        try { Function.Call("ATTACH_OBJECT_TO_PED", g.obj, me, bone, (float)off[0], (float)off[1], (float)off[2], (float)r[0], (float)r[1], (float)r[2], 0); } catch { }
        g.mvG = G2; g.mvCtr = c2; pfGun++;
        long el = sw.ElapsedTicks - t0; pfTicks += el; if (el > pfMax) pfMax = el;
    }
    // the sling's pieces follow his shoulders / hips, and the gun over their last 15 cm at each end. (r1203 band b) sl23:
    // 53-61 pieces a frame while he ran = 3.7-4.3 ms; now at most MaxMoves a frame, the furthest off first, 1.5 mm / 1.2 deg
    readonly List<int> mvIdx = new List<int>(); readonly List<double> mvScore = new List<double>(); readonly List<double[]> mvP = new List<double[]>(), mvG = new List<double[]>();
    void StrapMove(Ped me, Gun g)
    {
        if (g.at < 0 || g.at > 2 || g.spWant == null || !g.spAttached || !g.spShown || g.sp.Count < g.spWant.Count) return;
        long t0 = sw.ElapsedTicks;
        double[] Rm, T; MotionOf(g, out Rm, out T);
        mvIdx.Clear(); mvScore.Clear(); mvP.Clear(); mvG.Clear();
        for (int i = 0; i < g.spWant.Count; i++)
        {
            VISlingStrap.Piece pc = g.spWant[i]; if (pc.f0 == null) continue;
            if (pc.w == null) pc.w = SkinW(pc.p);
            double gw = g.piv == null ? 0 : 1 - SmoothStep(0, 0.15, pc.endD);
            double[] p2 = Follow(pc.p, pc.w, gw, g.piv, Rm, T), f2 = Follow(pc.f0, pc.w, gw, g.piv, Rm, T), b2 = Follow(pc.b0, pc.w, gw, g.piv, Rm, T);
            double[] X = VISlingMath.Norm(VISlingMath.Sub(f2, b2)), Y = pc.Y0;
            if (gw > 0) Y = VISlingMath.Add(VISlingMath.Scale(Y, 1 - gw), VISlingMath.Scale(VISlingMath.MulV(Rm, Y), gw));
            Y = VISlingMath.Norm(VISlingMath.Sub(Y, VISlingMath.Scale(X, Dt3(Y, X))));
            if (VISlingMath.Len(X) < 0.5 || VISlingMath.Len(Y) < 0.5) continue;
            double[] Z = Cr(X, Y); Y = Cr(Z, X);
            double[] G2 = VISlingMath.Cols(X, Y, Z), lp = pc.lp ?? pc.p, lG = pc.lG ?? pc.G;
            double dp = VISlingMath.Len(VISlingMath.Sub(p2, lp)), da = VISlingMath.AngDeg(G2, lG);
            if (dp < 0.0015 && da < 1.2) continue;
            mvIdx.Add(i); mvScore.Add(dp / 0.0015 + da / 1.2); mvP.Add(p2); mvG.Add(G2);
        }
        int n = mvIdx.Count, take = Math.Min(n, Math.Max(1, MaxMoves / Math.Max(1, backShown)));
        if (n > take)      // the furthest off first
        {
            int[] ord = new int[n]; double[] key = new double[n];
            for (int k = 0; k < n; k++) { ord[k] = k; key[k] = -mvScore[k]; }
            Array.Sort(key, ord);
            int[] keep = new int[take]; Array.Copy(ord, keep, take); Array.Sort(keep);
            List<int> i2 = new List<int>(); List<double[]> p2l = new List<double[]>(), g2l = new List<double[]>();
            foreach (int k in keep) { i2.Add(mvIdx[k]); p2l.Add(mvP[k]); g2l.Add(mvG[k]); }
            mvIdx.Clear(); mvIdx.AddRange(i2); mvP.Clear(); mvP.AddRange(p2l); mvG.Clear(); mvG.AddRange(g2l);
            pfCapped++;
        }
        if (mvIdx.Count > 0)
        {
            int bone = places[g.at].bone; double[] bp; double[] br = BoneR(bone, out bp); double[] brT = VISlingMath.Tr(br);
            for (int k = 0; k < mvIdx.Count; k++)
            {
                int i = mvIdx[k]; VISlingStrap.Piece pc = g.spWant[i]; double[] p2 = mvP[k], G2 = mvG[k];
                double[] L = VISlingMath.Mul(brT, G2);
                double[] d = VISlingMath.Sub(p2, bp), off = VISlingMath.MulV(brT, d);
                if (offMode == 1) off = d; else if (offMode == 2) off = VISlingMath.MulV(VISlingMath.Tr(L), off);
                double[] r = VISlingMath.Decompose(order, sign, L);
                if (StrapDetach) { try { Function.Call("DETACH_OBJECT", g.sp[i], false); } catch { } }
                try { Function.Call("ATTACH_OBJECT_TO_PED", g.sp[i], me, bone, (float)off[0], (float)off[1], (float)off[2], (float)r[0], (float)r[1], (float)r[2], 0); } catch { }
                pc.lp = p2; pc.lG = G2; pfStrap++;
            }
        }
        long el = sw.ElapsedTicks - t0; pfTicks += el; if (el > pfMax) pfMax = el;
    }
    // (r1203 band b) how far each piece really is from where it was last attached (his upper back's frame now): the check
    // that a re-attach without DETACH_OBJECT moves it (the attached objects' positions trail by a frame: mm while he stands)
    string StrapErr(Gun g)
    {
        if (skRw == null || g.spWant == null || g.sp.Count < g.spWant.Count) return "no frame";
        double sum = 0, mx = 0; int n = 0;
        for (int i = 0; i < g.spWant.Count; i++)
        {
            VISlingStrap.Piece pc = g.spWant[i]; double[] lp = pc.lp ?? pc.p; double[] w;
            try { w = D3(g.sp[i].Position); } catch { continue; }
            double[] want = VISlingMath.Add(VISlingMath.MulV(skRw, lp), skTw);
            double e = VISlingMath.Len(VISlingMath.Sub(w, want)); sum += e; mx = Math.Max(mx, e); n++;
        }
        return n == 0 ? "none" : "avg " + F(sum / n) + " max " + F(mx) + " m (" + n + ")";
    }
    double[] Follow(double[] x, double[] w, double gw, double[] piv, double[] Rm, double[] T)
    {
        double[] sk = SkinAt(x, w);
        if (gw <= 0 || piv == null) return sk;
        double[] gm = Moved(x, piv, Rm, T);
        return VISlingMath.Add(VISlingMath.Scale(sk, 1 - gw), VISlingMath.Scale(gm, gw));
    }
    void CountFrame() { pfFrames++; }

    // ------------------------------------------------------------------ the probe: ATTACH_OBJECT_TO_PED's rotation order
    // A small object in his chest is attached 5 times while he stands still: plain, moved 10 cm along the bone, turned by a
    // known (rx, ry, rz), both, plain again. The turn it shows (GET_OBJECT_QUATERNION) picks the order among 12; the
    // move says which frame offsets are in. Then the frames of the other bones the placements use. Saved to VISling.calib.
    bool CalStill(Ped me)
    {
        try
        {
            if (me.isInVehicle() || !Function.Call<bool>("IS_CHAR_VISIBLE", me) || Function.Call<bool>("IS_SCREEN_FADED_OUT")) return false;
            if (me.Velocity.Length() > 0.15f) return false;
            if (Function.Call<bool>("HAS_CUTSCENE_LOADED") && !Function.Call<bool>("HAS_CUTSCENE_FINISHED")) return false;
            return true;
        }
        catch { return false; }
    }
    void CalAbort()
    {
        if (calObj != null) { try { if (calObj.Exists()) { Function.Call("DETACH_OBJECT", calObj, false); calObj.Delete(); } } catch { } calObj = null; SaveObjs(); }
        calStep = -1;
    }
    void CalAttach(Ped me, int bone, double ox, double oy, double oz, double[] r)
    {
        try { Function.Call("DETACH_OBJECT", calObj, false); } catch { }
        Function.Call("ATTACH_OBJECT_TO_PED", calObj, me, bone, (float)ox, (float)oy, (float)oz, (float)r[0], (float)r[1], (float)r[2], 0);
        calTicks = 0; calAt = Now();
    }
    double[] ObjQ(GTA.Object o)
    {
        GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float), w = typeof(float);
        Function.Call("GET_OBJECT_QUATERNION", o, x, y, z, w);
        return new double[] { (float)x, (float)y, (float)z, (float)w };
    }
    void CalTick(Ped me, double now)
    {
        if (calFails >= 4) return;
        if (!CalStill(me)) { if (calStep >= 0) { CalAbort(); Log("probe: he moved - again when he stands still"); } return; }
        try
        {
            if (calStep < 0)
            {
                if (now - startAt < 2.0) return;
                if (calModel == 0)
                {
                    try { int h = new Model(CalibModel).Hash; if (Function.Call<bool>("IS_MODEL_IN_CDIMAGE", h)) calModel = h; } catch { }
                    if (calModel == 0) foreach (Gun g in guns.Values) { calModel = g.model; break; }
                    if (calModel == 0) return;
                }
                if (!Function.Call<bool>("HAS_MODEL_LOADED", calModel)) { Function.Call("REQUEST_MODEL", calModel); return; }
                Vector3 at = me.Position + new Vector3(0f, 0f, -8f);
                GTA.Object o = null;
                try { o = World.CreateObject(new Model(calModel), at); } catch { }
                if (o == null || !o.Exists()) { try { GTA.Native.Pointer po = typeof(GTA.Object); Function.Call("CREATE_OBJECT", calModel, at.X, at.Y, at.Z, po, true); o = po; } catch { } }
                if (o == null || !o.Exists()) { calFails++; Log("probe: no object of " + CalibModel + " (" + calFails + ")"); calModel = 0; return; }
                try { o.Collision = false; } catch { }
                try { Function.Call("MARK_MODEL_AS_NO_LONGER_NEEDED", calModel); } catch { }
                calObj = o; SaveObjs();
                calBones.Clear(); calBones.Add(13985);
                foreach (VISlingMath.Place p in places) if (!calBones.Contains(p.bone)) calBones.Add(p.bone);
                calHead = me.Heading; calStep = 0; CalAttach(me, 13985, 0, 0, 0, new double[3]);
                return;
            }
            if (calObj == null || !calObj.Exists()) { CalAbort(); return; }
            calTicks++;
            if (calTicks < 4 || now - calAt < 0.15) return;
            if (calStep <= 4)
            {
                cp[calStep] = calObj.Position; cq[calStep] = ObjQ(calObj);
                calStep++;
                double[] z = new double[3];
                if (calStep == 1) CalAttach(me, 13985, ProbeOff, 0, 0, z);
                else if (calStep == 2) CalAttach(me, 13985, 0, 0, 0, Probe);
                else if (calStep == 3) CalAttach(me, 13985, ProbeOff, 0, 0, Probe);
                else if (calStep == 4) CalAttach(me, 13985, 0, 0, 0, z);
                else
                {
                    if (!CalEvaluate(me)) { CalAbort(); calFails++; if (calFails >= 4) Log("probe: gave up - attach order " + order + (sign > 0 ? "+" : "-") + " (set EulerOrder in VISling.ini)"); return; }
                    calBoneI = 1;
                    if (calBoneI < calBones.Count) CalAttach(me, calBones[calBoneI], 0, 0, 0, z);
                }
                return;
            }
            // the other bones' frames
            if (calBoneI < calBones.Count)
            {
                MeasureFrame(me, calBones[calBoneI], calObj.Position, ObjQ(calObj));
                calBoneI++;
                if (calBoneI < calBones.Count) { CalAttach(me, calBones[calBoneI], 0, 0, 0, new double[3]); return; }
            }
            CalAbort(); calDone = true; SaveCalib();
            foreach (Gun g in guns.Values) g.key = "";      // attach again with the measured order
            Log("probe: done - attach order " + order + (sign > 0 ? "+" : "-") + ", offsets in the " + (offMode == 0 ? "bone's" : offMode == 1 ? "ped's" : "object's") + " frame");
        }
        catch (Exception ex) { Log("probe: " + ex.Message); CalAbort(); calFails++; }
    }
    double[] TrueR(double[] q) { double[] m = VISlingMath.QToM(q[0], q[1], q[2], q[3]); return qmode == 1 ? VISlingMath.Tr(m) : m; }
    static double HeadDiff(double a, double b) { double d = (a - b) % 360.0; if (d > 180) d -= 360; if (d < -180) d += 360; return d; }
    void MeasureFrame(Ped me, int bone, Vector3 pos, double[] q)
    {
        double[] rp = VISlingMath.RotZ(me.Heading);
        double[] m = VISlingMath.Mul(VISlingMath.Tr(rp), TrueR(q));
        double[] p = VISlingMath.MulV(VISlingMath.Tr(rp), D3(pos - me.Position));
        measFrame[bone] = m; measPos[bone] = p;
        VISlingData.BoneBind b; string cmp = "";
        if (VISlingData.Bind.TryGetValue(bone, out b)) { double pf = VISlingMath.PoseFreeAng(b.r, m); cmp = " - " + F(VISlingMath.AngDeg(b.r, m)) + " deg from the bind pose (" + F(pf) + " without his pose's turn: " + (pf > FrameTolerance ? "measured frame used" : "bind frame kept") + "), position " + V(p) + " (bind " + V(b.p) + ")"; }
        Log("probe: bone " + bone + " frame X " + V(VISlingMath.Col(m, 0)) + " Y " + V(VISlingMath.Col(m, 1)) + " Z " + V(VISlingMath.Col(m, 2)) + cmp);
    }
    bool CalEvaluate(Ped me)
    {
        double[] R0 = VISlingMath.QToM(cq[0][0], cq[0][1], cq[0][2], cq[0][3]), R2 = VISlingMath.QToM(cq[2][0], cq[2][1], cq[2][2], cq[2][3]), R4 = VISlingMath.QToM(cq[4][0], cq[4][1], cq[4][2], cq[4][3]);
        double drift = VISlingMath.AngDeg(R0, R4), pdrift = (cp[4] - cp[0]).Length();
        Log("probe: q0 " + V(new double[] { cq[0][0], cq[0][1], cq[0][2] }) + " " + F(cq[0][3]) + ", q2 " + V(new double[] { cq[2][0], cq[2][1], cq[2][2] }) + " " + F(cq[2][3]) + ", drift " + F(drift) + " deg / " + F(pdrift) + " m");
        if (drift > 2.0 || pdrift > 0.015 || Math.Abs(HeadDiff(me.Heading, calHead)) > 1.5) { Log("probe: he moved during it - again"); return false; }
        if (VISlingMath.AngDeg(R0, R2) < 1.0) { Log("probe: the turned object reports no turn (GET_OBJECT_QUATERNION of attached objects?) - again"); return false; }
        // how the quaternion reads (a transposed reading would mimic the reversed order): the plain object on his upper back
        // has to look like the bone (X up, Y forward, Z left) in the ped's axes - plain or transposed, whichever is nearer
        double[] rp = VISlingMath.RotZ(me.Heading), spine = VISlingData.Bind[13985].r;
        double a0 = VISlingMath.AngDeg(spine, VISlingMath.Mul(VISlingMath.Tr(rp), R0)), a1 = VISlingMath.AngDeg(spine, VISlingMath.Mul(VISlingMath.Tr(rp), VISlingMath.Tr(R0)));
        qmode = a1 + 10 < a0 ? 1 : 0;
        Log("probe: the plain object is " + F(a0) + " deg from his spine's bind frame (" + F(a1) + " read transposed) -> quaternion read " + (qmode == 0 ? "plain" : "transposed"));
        double[] R0t = qmode == 1 ? VISlingMath.Tr(R0) : R0, R2t = qmode == 1 ? VISlingMath.Tr(R2) : R2;
        string bo = null; int bs = 1, bm = 0; double best = 999, second = 999; string table = "";
        for (int m = 0; m < 2; m++)
        {
            // m 0: the turn is in the bone's frame (object = bone * turn); m 1: about the world's axes (object = turn * bone)
            double[] L = m == 0 ? VISlingMath.Mul(VISlingMath.Tr(R0t), R2t) : VISlingMath.Mul(R2t, VISlingMath.Tr(R0t));
            foreach (string o in VISlingMath.Orders)
                for (int s = 1; s >= -1; s -= 2)
                {
                    double e = VISlingMath.AngDeg(L, VISlingMath.Compose(o, s, Probe));
                    if (e < 20) table += " " + (m == 0 ? "" : "world:") + o + (s > 0 ? "+" : "-") + "=" + e.ToString("0.0", CultureInfo.InvariantCulture);
                    if (e < best) { second = best; best = e; bo = o; bs = s; bm = m; } else if (e < second) second = e;
                }
        }
        Log("probe: best " + (bm == 0 ? "" : "world:") + bo + (bs > 0 ? "+" : "-") + " " + F(best) + " deg, next " + F(second) + " deg |" + table);
        if (best > 3.0) { Log("probe: no order fits within 3 deg - again"); return false; }
        if (bm == 1) Log("probe: WARNING the turn is about the world's axes, not the bone's (placements will be off)");
        if (!calForced) { order = bo; sign = bs; }
        calErr = best;
        // the offset's frame
        double[] d1 = D3(cp[1] - cp[0]), d3 = D3(cp[3] - cp[2]);
        double[] inBone = VISlingMath.MulV(VISlingMath.Tr(R0t), d1), inPed = VISlingMath.MulV(VISlingMath.Tr(VISlingMath.RotZ(me.Heading)), d1);
        double[] want = { ProbeOff, 0, 0 };
        double[] Lp = VISlingMath.Compose(order, sign, Probe);
        double[] d3b = VISlingMath.MulV(VISlingMath.Tr(R0t), d3), turned = VISlingMath.MulV(Lp, want);
        if (VISlingMath.Len(VISlingMath.Sub(inBone, want)) < 0.015) offMode = VISlingMath.Len(VISlingMath.Sub(d3b, turned)) < 0.015 && VISlingMath.Len(VISlingMath.Sub(d3b, want)) > 0.015 ? 2 : 0;
        else if (VISlingMath.Len(VISlingMath.Sub(inPed, want)) < 0.015) offMode = 1;
        else Log("probe: WARNING the 10 cm offset moved it " + V(inBone) + " in the bone's frame, " + V(inPed) + " in the ped's - kept bone frame");
        Log("probe: offset in bone frame " + V(inBone) + ", with the turn " + V(d3b) + " -> offsets in the " + (offMode == 0 ? "bone's" : offMode == 1 ? "ped's" : "object's") + " frame");
        MeasureFrame(me, 13985, cp[0], cq[0]);
        return true;
    }

    // ------------------------------------------------------------------ test hook: lines added to <game>\visling_test.txt
    //   give T [ammo] | select T (0 = unarmed) | remove T | off | on | dump | calib (measure again) | reload (VISling.ini)
    DateTime testStamp; int testDone;
    int testLook;
    void TestHook(Ped me)
    {
        try
        {
            if (unchecked(Environment.TickCount - testLook) < 100 && testLook != 0) return; testLook = Environment.TickCount;
            string p = Path.Combine(dir, "visling_test.txt"); if (!Disk.There(p)) return;
            DateTime st = File.GetLastWriteTimeUtc(p); if (st == testStamp) return; testStamp = st;
            string[] all = File.ReadAllLines(p); try { File.Delete(p); } catch { } testDone = 0;      // (read whole + deleted: the test runner overwrites it)
            for (int li = testDone; li < all.Length; li++)
            {
                testDone = li + 1; string[] a = all[li].Trim().Split(new char[] { ' ' }, StringSplitOptions.RemoveEmptyEntries); if (a.Length == 0) continue;
                Log("test: " + all[li].Trim());
                string c = a[0].ToLowerInvariant(); int t = 0; if (a.Length > 1) int.TryParse(a[1], out t);
                if (c == "give") { try { Function.Call("GIVE_WEAPON_TO_CHAR", me, t, a.Length > 2 ? int.Parse(a[2]) : 120, false); } catch (Exception ex) { Log("test: " + ex.Message); } lastScan = -9; }
                else if (c == "select") { try { Function.Call("SET_CURRENT_CHAR_WEAPON", me, t, true); } catch (Exception ex) { Log("test: " + ex.Message); } }
                else if (c == "remove") { try { Function.Call("REMOVE_WEAPON_FROM_CHAR", me, t); } catch (Exception ex) { Log("test: " + ex.Message); } lastScan = -9; }
                else if (c == "off") Enabled = false;
                else if (c == "on") { Enabled = true; lastScan = -9; }
                else if (c == "dump") Dump(me);
                else if (c == "calib") { try { File.Delete(calFile); } catch { } CalAbort(); calDone = false; calFails = 0; measFrame.Clear(); measPos.Clear(); startAt = Now() - 2; if (calForced) ApplyForcedOrder(); }
                else if (c == "reload") { LoadIni(); foreach (Gun g in guns.Values) g.key = ""; }
                else if (c == "grip") { gripN = t > 0 ? t : 1; Log("grip: logging " + gripN + " frames"); }      // (r1203 draw)
                else if (c == "selectanim") { try { Function.Call("SET_CURRENT_CHAR_WEAPON", me, t, false); } catch (Exception ex) { Log("test: " + ex.Message); } }      // (r1203 draw) with the game's own (un)holster
                else if (c == "drawhide") { DrawHide = t; Log("draw: DrawHide " + t); }      // (r1203 draw)
                else if (c == "drawanims") { DrawAnims = t != 0; Log("draw: DrawAnims " + DrawAnims); }
                else if (c == "drawspeed") { DrawSpeed = t / 100.0; GameClipSpeed = t / 100.0; Log("draw: speed " + F(DrawSpeed)); }
                else if (c == "kick") { swOv += 1.2; swSv += 0.9; swBv += 0.15; Log("band: kick"); }      // (r1203 band) a push to see the swing
                else if (c == "detach") { StrapDetach = t != 0; Log("band: strap re-attach " + (StrapDetach ? "detaches first" : "without detach")); }      // (r1203 band b)
                else if (c == "straps") { Straps = t != 0; foreach (Gun g in guns.Values) if (!Straps) StrapDrop(g); else g.spKey = ""; }      // (r1203 straps)
                else if (c == "strapcheck") { strapState = 0; strapImgAt = 0; strapFake = t != 0; foreach (Gun g in guns.Values) { StrapDrop(g); g.spKey = ""; } Log("straps: the piece model is checked again" + (strapFake ? " (test: judged the 4 m race flag)" : "")); }      // (1209 B20)
                else if (c == "strapmax") { MaxStrapPieces = Math.Max(10, t); foreach (Gun g in guns.Values) g.spKey = ""; Log("straps: MaxStrapPieces " + MaxStrapPieces); }      // (1209 B20)
            }
        }
        catch (Exception ex) { Log("test: " + ex.Message); }
    }
    // (r1203 draw) test hook "grip N": his right hand's frame and the in-hand weapon's, in world points (origin, +x, +y, +z
    // at 10 cm), every frame for N frames
    int gripN; GTA.Object gripProbe;
    static readonly double[][] GripAx = { new double[] { 0, 0, 0 }, new double[] { 0.1, 0, 0 }, new double[] { 0, 0.1, 0 }, new double[] { 0, 0, 0.1 } };
    void GripLog(Ped me)
    {
        try
        {
            int w = 0; try { GTA.Native.Pointer wp = typeof(int); Function.Call("GET_CURRENT_CHAR_WEAPON", me, wp); w = (int)wp; } catch { }
            int model = 0; try { GTA.Native.Pointer pm = typeof(int); Function.Call("GET_WEAPONTYPE_MODEL", w, pm); model = (int)pm; } catch { }
            StringBuilder sb = new StringBuilder("grip: w " + w + " hand");
            // the hand's ATTACH frame: an invisible probe (a strap piece) attached to Char_R_Hand at zero offset / turn
            // (GET_PED_BONE_POSITION with offsets gave zeros, sl27)
            if (gripProbe == null || !gripProbe.Exists())
            {
                gripProbe = null; Function.Call("REQUEST_MODEL", strapModel);
                if (Function.Call<bool>("HAS_MODEL_LOADED", strapModel))
                {
                    GTA.Object po = World.CreateObject(new Model(strapModel), me.Position + new Vector3(0f, 0f, -8f));
                    if (po != null && po.Exists()) { try { po.Collision = false; po.Visible = false; } catch { } Function.Call("ATTACH_OBJECT_TO_PED", po, me, 1232, 0f, 0f, 0f, 0f, 0f, 0f, 0); gripProbe = po; }
                }
            }
            if (gripProbe == null) sb.Append(" none");
            else foreach (double[] a in GripAx)
            {
                GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float);
                Function.Call("GET_OFFSET_FROM_OBJECT_IN_WORLD_COORDS", gripProbe, (float)a[0], (float)a[1], (float)a[2], x, y, z);
                sb.Append(" " + F((float)x) + " " + F((float)y) + " " + F((float)z));
            }
            sb.Append(" | obj"); bool found = false;
            if (model != 0)
                foreach (GTA.Object o in World.GetAllObjects(new Model(model)))
                {
                    if (o == null || !o.Exists() || (o.Position - me.Position).Length() > 2.5f) continue;
                    bool mine = false; foreach (Gun g in guns.Values) if (g.obj != null && g.obj == o) mine = true;
                    if (mine) continue;
                    foreach (double[] a in GripAx)
                    {
                        GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float);
                        Function.Call("GET_OFFSET_FROM_OBJECT_IN_WORLD_COORDS", o, (float)a[0], (float)a[1], (float)a[2], x, y, z);
                        sb.Append(" " + F((float)x) + " " + F((float)y) + " " + F((float)z));
                    }
                    found = true; break;
                }
            if (!found) sb.Append(" none");
            sb.Append(" | ped " + F(me.Position.X) + " " + F(me.Position.Y) + " " + F(me.Position.Z) + " h " + F(me.Heading));
            Log(sb.ToString());
        }
        catch (Exception ex) { Log("grip: " + ex.Message); gripN = 0; }
    }
    // ------------------------------------------------------------------ (r1203 draw) the draw / holster of the gun on Back1
    // GTA 6 (p1 0:57:26-29): his right hand takes the hung gun at the small of his back, the gun slides down through his
    // hand as he pulls it off his back, muzzle down beside his right leg, then the weapon's own unholster brings it up;
    // the holster the other way round. The gun in his hand is a copy: the one on his back stays attached where it hangs
    // (hidden while the copy is out), so the hand takes it from there and gives it back there.
    public bool DrawAnims = true; public double DrawSpeed = 1.0, GameClipSpeed = 1.0; public int DrawHide = 0;
    const string DrawDict = "visling@draw";
    const int DGrab = 9, DSide = 16, DN = 25, HSide = 12, HGrab = 17, HN = 28;
    static readonly double[] GripDefault = new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 };      // the game's AK in his hand (sl28, the probe on Char_R_Hand): pos + quat
    // the gun in his hand's frame per frame of our clips (sling\drawclip.py: muzzle down, sliding through his hand)
    static readonly double[][] DrawT = {
        new double[] { -0.13250, 0.31079, -0.16609, 0.86172, 0.03263, -0.01656, 0.50606 },
        new double[] { -0.11422, 0.29679, -0.15198, 0.85973, 0.00318, -0.05093, 0.50819 },
        new double[] { -0.06264, 0.24892, -0.11778, 0.83821, -0.08892, -0.13477, 0.52089 },
        new double[] { 0.00301, 0.15940, -0.06839, 0.75927, -0.24401, -0.22232, 0.56084 },
        new double[] { 0.05111, 0.06370, 0.00915, 0.59344, -0.41748, -0.25173, 0.64044 },
        new double[] { 0.08863, 0.03381, 0.09606, 0.36752, -0.52676, -0.19538, 0.74113 },
        new double[] { 0.13345, 0.06686, 0.13263, 0.15327, -0.53933, -0.09276, 0.82282 },
        new double[] { 0.16884, 0.10304, 0.11743, 0.00007, -0.49997, -0.00020, 0.86604 },
        new double[] { 0.15709, 0.08260, 0.11398, -0.03309, -0.49433, 0.01878, 0.86844 },
        new double[] { 0.14066, 0.04493, 0.11313, 0.00005, -0.49996, -0.00014, 0.86605 },
        new double[] { 0.14984, 0.03471, 0.11726, -0.00369, -0.49061, -0.03973, 0.87046 },
        new double[] { 0.17437, 0.00441, 0.12114, -0.00797, -0.44590, -0.13298, 0.88511 },
        new double[] { 0.20981, -0.03733, 0.10606, -0.00567, -0.34297, -0.22364, 0.91232 },
        new double[] { 0.24975, -0.06434, 0.06278, 0.00112, -0.19725, -0.25021, 0.94788 },
        new double[] { 0.28406, -0.05397, 0.00911, 0.00823, -0.06356, -0.19241, 0.97922 },
        new double[] { 0.30349, -0.01367, -0.02776, 0.02441, 0.01480, -0.08936, 0.99559 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 } };
    static readonly double[][] HolT = {
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.30625, 0.02902, -0.03850, 0.07533, 0.04301, -0.00128, 0.99623 },
        new double[] { 0.29806, -0.02885, -0.01807, 0.02633, -0.00484, -0.12657, 0.99160 },
        new double[] { 0.25822, -0.06590, 0.04851, 0.01642, -0.16016, -0.24446, 0.95620 },
        new double[] { 0.20248, -0.03165, 0.11027, 0.00266, -0.36428, -0.21326, 0.90654 },
        new double[] { 0.15812, 0.02392, 0.11995, -0.00306, -0.47824, -0.07551, 0.87497 },
        new double[] { 0.14066, 0.04493, 0.11313, 0.00005, -0.49996, -0.00014, 0.86605 },
        new double[] { 0.15647, 0.08198, 0.11439, -0.03008, -0.49504, 0.01705, 0.86818 },
        new double[] { 0.16884, 0.10304, 0.11743, 0.00007, -0.49997, -0.00020, 0.86604 },
        new double[] { 0.13832, 0.07169, 0.13279, 0.13275, -0.53636, -0.08118, 0.82952 },
        new double[] { 0.09872, 0.03815, 0.11072, 0.31397, -0.53784, -0.17344, 0.76293 },
        new double[] { 0.06421, 0.04313, 0.04265, 0.51593, -0.46814, -0.24092, 0.67574 },
        new double[] { 0.02954, 0.10893, -0.03461, 0.68975, -0.33143, -0.24770, 0.59418 },
        new double[] { -0.02159, 0.19832, -0.08976, 0.79940, -0.17830, -0.19252, 0.54047 },
        new double[] { -0.07848, 0.26534, -0.12781, 0.84764, -0.05879, -0.11081, 0.51553 },
        new double[] { -0.11856, 0.30029, -0.15516, 0.86051, 0.01030, -0.04312, 0.50750 },
        new double[] { -0.13250, 0.31079, -0.16609, 0.86172, 0.03263, -0.01656, 0.50606 } };
    // (sl31) the gun hung on his back in his hand's frame per frame of the holster: the live one is compared with it at the
    // same frame (sl31 compared it with the grab frame's while his hand was still at his hip: the gun kicked out ~45 deg)
    static readonly double[][] HolB = {
        new double[] { -0.01101, 0.43768, 0.05331, 0.94804, 0.07366, -0.23970, -0.19582 },
        new double[] { -0.01708, 0.43876, 0.04270, 0.95574, 0.07294, -0.23939, -0.15470 },
        new double[] { -0.03088, 0.43894, 0.01841, 0.96736, 0.07312, -0.23588, -0.05682 },
        new double[] { -0.04483, 0.43444, -0.00789, 0.96943, 0.07534, -0.22627, 0.05774 },
        new double[] { -0.05001, 0.42552, -0.02530, 0.96286, 0.07454, -0.21286, 0.14845 },
        new double[] { -0.04096, 0.41659, -0.02970, 0.95589, 0.06533, -0.19693, 0.20792 },
        new double[] { -0.02378, 0.40456, -0.02720, 0.94828, 0.04976, -0.17866, 0.25764 },
        new double[] { -0.00696, 0.38475, -0.02411, 0.93897, 0.03190, -0.16227, 0.30163 },
        new double[] { 0.00289, 0.35663, -0.02678, 0.92659, 0.01634, -0.15096, 0.34405 },
        new double[] { -0.00248, 0.32349, -0.03188, 0.91396, 0.01293, -0.12936, 0.38441 },
        new double[] { -0.01300, 0.28717, -0.03289, 0.90177, 0.01669, -0.09676, 0.42091 },
        new double[] { -0.00957, 0.24704, -0.03131, 0.88359, 0.00673, -0.07533, 0.46211 },
        new double[] { 0.01981, 0.20051, -0.03180, 0.84667, -0.04275, -0.08175, 0.52405 },
        new double[] { 0.07421, 0.12610, -0.03112, 0.74962, -0.16103, -0.11947, 0.63076 },
        new double[] { 0.11640, 0.03940, 0.00413, 0.55378, -0.31814, -0.13682, 0.75722 },
        new double[] { 0.13153, 0.00663, 0.06773, 0.29765, -0.43927, -0.09804, 0.84193 },
        new double[] { 0.13775, 0.02812, 0.10605, 0.08430, -0.49077, -0.03269, 0.86659 },
        new double[] { 0.14066, 0.04493, 0.11313, 0.00005, -0.49996, -0.00014, 0.86605 },
        new double[] { 0.15647, 0.08198, 0.11439, -0.03008, -0.49504, 0.01705, 0.86818 },
        new double[] { 0.16884, 0.10304, 0.11743, 0.00007, -0.49997, -0.00020, 0.86604 },
        new double[] { 0.13832, 0.07169, 0.13279, 0.13275, -0.53636, -0.08118, 0.82952 },
        new double[] { 0.09872, 0.03815, 0.11072, 0.31397, -0.53784, -0.17344, 0.76293 },
        new double[] { 0.06421, 0.04313, 0.04265, 0.51593, -0.46814, -0.24092, 0.67574 },
        new double[] { 0.02954, 0.10893, -0.03461, 0.68975, -0.33143, -0.24770, 0.59418 },
        new double[] { -0.02159, 0.19832, -0.08976, 0.79940, -0.17830, -0.19252, 0.54047 },
        new double[] { -0.07848, 0.26534, -0.12781, 0.84764, -0.05879, -0.11081, 0.51553 },
        new double[] { -0.11856, 0.30029, -0.15516, 0.86051, 0.01030, -0.04312, 0.50750 },
        new double[] { -0.13250, 0.31079, -0.16609, 0.86172, 0.03263, -0.01656, 0.50606 } };
    // (sl33) the gun on Back2 (his left shoulder): his LEFT hand takes it, brings it down beside his left leg, swings it
    // across the front into his right hand (the weapon's own unholster from f3: u2_); the holster the other way. Tables
    // in his left hand's frame (sling\drawclip2.py)
    const int D2Grab = 9, D2Side = 13, D2Hand = 23, D2N = 16, K2N = 24, H2Hand = 15, H2Side = 25, H2Grab = 29, H2N = 16, U2N = 24;
    static readonly double[][] DrawT2 = {
        new double[] { -0.14484, 0.16377, 0.17118, -0.74840, -0.03033, -0.15235, 0.64480 },
        new double[] { -0.13184, 0.15562, 0.15780, -0.74224, -0.00085, -0.18150, 0.64509 },
        new double[] { -0.09340, 0.12712, 0.12107, -0.71328, 0.09027, -0.24778, 0.64938 },
        new double[] { -0.03798, 0.07420, 0.06006, -0.63519, 0.24176, -0.30270, 0.66818 },
        new double[] { 0.01565, 0.02477, -0.02849, -0.48968, 0.40969, -0.29007, 0.71290 },
        new double[] { 0.06531, 0.02692, -0.11200, -0.30209, 0.51586, -0.19941, 0.77644 },
        new double[] { 0.11330, 0.06813, -0.14216, -0.12843, 0.53190, -0.08200, 0.83299 },
        new double[] { 0.14635, 0.10218, -0.12884, -0.00407, 0.50061, 0.01113, 0.86559 },
        new double[] { 0.13340, 0.08178, -0.12672, 0.02492, 0.49798, 0.02983, 0.86632 },
        new double[] { 0.11847, 0.04393, -0.12517, -0.00389, 0.50059, 0.01125, 0.86561 },
        new double[] { 0.11847, 0.04394, -0.12516, -0.00389, 0.50058, 0.01125, 0.86561 },
        new double[] { 0.11847, 0.04395, -0.12517, -0.00389, 0.50059, 0.01126, 0.86560 },
        new double[] { 0.11846, 0.04395, -0.12518, -0.00390, 0.50060, 0.01126, 0.86560 },
        new double[] { 0.11845, 0.04394, -0.12518, -0.00390, 0.50061, 0.01125, 0.86559 },
        new double[] { 0.11844, 0.04392, -0.12517, -0.00391, 0.50063, 0.01123, 0.86558 },
        new double[] { 0.11845, 0.04389, -0.12518, -0.00395, 0.50063, 0.01120, 0.86558 },
        new double[] { 0.11846, 0.04389, -0.12516, -0.00396, 0.50062, 0.01121, 0.86559 },
        new double[] { 0.11849, 0.04389, -0.12516, -0.00395, 0.50059, 0.01118, 0.86560 },
        new double[] { 0.11849, 0.04390, -0.12516, -0.00396, 0.50059, 0.01119, 0.86561 },
        new double[] { 0.11850, 0.04392, -0.12516, -0.00391, 0.50057, 0.01122, 0.86561 },
        new double[] { 0.11850, 0.04393, -0.12516, -0.00391, 0.50057, 0.01124, 0.86562 },
        new double[] { 0.11851, 0.04393, -0.12516, -0.00391, 0.50057, 0.01126, 0.86562 },
        new double[] { 0.11851, 0.04393, -0.12517, -0.00391, 0.50057, 0.01127, 0.86561 },
        new double[] { 0.11851, 0.04393, -0.12517, -0.00391, 0.50057, 0.01127, 0.86561 },
        new double[] { 0.11139, 0.04257, -0.12423, -0.02522, 0.50590, 0.02238, 0.86193 },
        new double[] { 0.09196, 0.03652, -0.12088, -0.08400, 0.51897, 0.05297, 0.84900 },
        new double[] { 0.06478, 0.02102, -0.11290, -0.17192, 0.53404, 0.09874, 0.82188 },
        new double[] { 0.03897, -0.00743, -0.09588, -0.27939, 0.54478, 0.15454, 0.77541 },
        new double[] { 0.02695, -0.04375, -0.06572, -0.39553, 0.54579, 0.21464, 0.70682 },
        new double[] { 0.03542, -0.07298, -0.02426, -0.50911, 0.53389, 0.27319, 0.61737 },
        new double[] { 0.05832, -0.08153, 0.01968, -0.61024, 0.50891, 0.32499, 0.51283 },
        new double[] { 0.08260, -0.06823, 0.05651, 0.69203, -0.47390, -0.36666, -0.40258 },
        new double[] { 0.09891, -0.04266, 0.08192, 0.75165, -0.43445, -0.39677, -0.29807 },
        new double[] { 0.10816, -0.00779, 0.09965, 0.79802, -0.39941, -0.42258, -0.15829 },
        new double[] { 0.10523, 0.01558, 0.10734, 0.82931, -0.36827, -0.41210, -0.08246 },
        new double[] { 0.10611, 0.00933, 0.10651, 0.81756, -0.36082, -0.42944, -0.13036 },
        new double[] { 0.11206, 0.00415, 0.11112, 0.80791, -0.35134, -0.44300, -0.16613 },
        new double[] { 0.10988, 0.00208, 0.11394, 0.80380, -0.34560, -0.45144, -0.17513 },
        new double[] { 0.10864, 0.00237, 0.11819, 0.80120, -0.32658, -0.46290, -0.19274 } };
    // (sl43) his left hand takes each Back2 gun on its own body, at the height it takes the AK (sl42 held every gun at the
    // AK's spot in its frame: the TLAD street sweeper, its grip at his shoulder, flew 45 cm into his hand); off his back
    // the gun slides through his hand to the AK's hold by the time his right hand takes the grip. Per clip: how far along
    // the gun (its x, m) from the AK's hold (sling\drawclip2.py SHIFT)
    // { on his back, at the hand-over }: a gun with no stock (street sweeper, sawn-off) has nothing at the AK's hold (on its
    // stock, behind the grip): his hand stays on its rear end, the gun nearer his body, his right hand takes the grip there
    static readonly Dictionary<string, double[]> Shift2 = new Dictionary<string, double[]> { { "e1_ak47", new double[] { 0.0004, 0.0000 } }, { "e1_baretta", new double[] { 0.0193, 0.0000 } }, { "e1_grnde_launch", new double[] { 0.0283, 0.0000 } }, { "e1_rifle", new double[] { 0.0109, 0.0000 } }, { "e1_sawnoff", new double[] { 0.1889, 0.0000 } }, { "e1_shotgun", new double[] { 0.2339, 0.0000 } }, { "e1_test_gun", new double[] { 0.2596, 0.0000 } }, { "e2_aa12", new double[] { 0.0057, 0.0000 } }, { "e2_ak47", new double[] { 0.0004, 0.0000 } }, { "e2_baretta", new double[] { 0.0193, 0.0000 } }, { "e2_dsr1", new double[] { -0.0539, 0.0000 } }, { "e2_grnde_launch", new double[] { 0.0283, 0.0000 } }, { "e2_m249", new double[] { -0.0248, 0.0000 } }, { "e2_rifle", new double[] { 0.0109, 0.0000 } }, { "e2_sawnoff", new double[] { 0.1889, 0.0000 } }, { "e2_shotgun", new double[] { 0.2339, 0.0000 } }, { "e2_test_gun", new double[] { 0.2596, 0.0000 } }, { "iv_ak47", new double[] { 0.0000, 0.0000 } }, { "iv_baretta", new double[] { 0.0193, 0.0000 } }, { "iv_rifle", new double[] { 0.0109, 0.0000 } }, { "iv_shotgun", new double[] { 0.2339, 0.0000 } } };
    double drShift, drShiftE;
    void HoldShiftOf(string clip, bool left)
    {
        drShift = 0; drShiftE = 0; if (!left) return;
        int i = clip.IndexOf('_'); double[] v; if (i > 0 && Shift2.TryGetValue(clip.Substring(i + 1), out v)) { drShift = v[0]; drShiftE = v[1]; }
    }
    double ShiftAt(double fd) { return fd <= D2Side ? drShift : drShiftE + (drShift - drShiftE) * (1 - Ease((fd - D2Side) / (double)(D2Hand - D2Side))); }      // fd: the draw's frame (the holster's f -> D2Side + H2Side - f)
    static double[] SX(double v) { return new double[] { -v, 0, 0, 0, 0, 0, 1 }; }
    static readonly double[][] HolT2 = {
        new double[] { 0.10864, 0.00237, 0.11819, 0.80120, -0.32658, -0.46290, -0.19274 },
        new double[] { 0.10988, 0.00208, 0.11394, 0.80380, -0.34560, -0.45144, -0.17513 },
        new double[] { 0.11206, 0.00415, 0.11112, 0.80791, -0.35134, -0.44300, -0.16613 },
        new double[] { 0.10611, 0.00933, 0.10651, 0.81756, -0.36082, -0.42944, -0.13036 },
        new double[] { 0.10523, 0.01558, 0.10734, 0.82931, -0.36827, -0.41210, -0.08246 },
        new double[] { 0.10816, -0.00779, 0.09965, 0.79802, -0.39941, -0.42258, -0.15829 },
        new double[] { 0.09891, -0.04266, 0.08192, 0.75165, -0.43445, -0.39677, -0.29807 },
        new double[] { 0.08260, -0.06823, 0.05651, 0.69203, -0.47390, -0.36666, -0.40258 },
        new double[] { 0.05832, -0.08153, 0.01968, -0.61024, 0.50891, 0.32499, 0.51283 },
        new double[] { 0.03542, -0.07298, -0.02426, -0.50911, 0.53389, 0.27319, 0.61737 },
        new double[] { 0.02695, -0.04375, -0.06572, -0.39553, 0.54579, 0.21464, 0.70682 },
        new double[] { 0.03897, -0.00743, -0.09588, -0.27939, 0.54478, 0.15454, 0.77541 },
        new double[] { 0.06478, 0.02102, -0.11290, -0.17192, 0.53404, 0.09874, 0.82188 },
        new double[] { 0.09196, 0.03652, -0.12088, -0.08400, 0.51897, 0.05297, 0.84900 },
        new double[] { 0.11139, 0.04257, -0.12423, -0.02522, 0.50590, 0.02238, 0.86193 },
        new double[] { 0.11851, 0.04393, -0.12517, -0.00391, 0.50057, 0.01127, 0.86561 },
        new double[] { 0.11851, 0.04393, -0.12517, -0.00391, 0.50057, 0.01127, 0.86561 },
        new double[] { 0.11851, 0.04393, -0.12516, -0.00391, 0.50057, 0.01126, 0.86562 },
        new double[] { 0.11850, 0.04393, -0.12516, -0.00391, 0.50057, 0.01124, 0.86562 },
        new double[] { 0.11850, 0.04392, -0.12516, -0.00391, 0.50057, 0.01122, 0.86561 },
        new double[] { 0.11849, 0.04390, -0.12516, -0.00396, 0.50059, 0.01119, 0.86561 },
        new double[] { 0.11849, 0.04389, -0.12516, -0.00395, 0.50059, 0.01118, 0.86560 },
        new double[] { 0.11846, 0.04389, -0.12516, -0.00396, 0.50062, 0.01121, 0.86559 },
        new double[] { 0.11845, 0.04389, -0.12518, -0.00395, 0.50063, 0.01120, 0.86558 },
        new double[] { 0.11844, 0.04392, -0.12517, -0.00391, 0.50063, 0.01123, 0.86558 },
        new double[] { 0.11845, 0.04394, -0.12518, -0.00390, 0.50061, 0.01125, 0.86559 },
        new double[] { 0.11846, 0.04395, -0.12518, -0.00390, 0.50060, 0.01126, 0.86560 },
        new double[] { 0.11847, 0.04395, -0.12517, -0.00389, 0.50059, 0.01126, 0.86560 },
        new double[] { 0.11847, 0.04394, -0.12516, -0.00389, 0.50058, 0.01125, 0.86561 },
        new double[] { 0.11847, 0.04393, -0.12517, -0.00389, 0.50059, 0.01125, 0.86561 },
        new double[] { 0.13340, 0.08178, -0.12672, 0.02492, 0.49798, 0.02983, 0.86632 },
        new double[] { 0.14635, 0.10218, -0.12884, -0.00407, 0.50061, 0.01113, 0.86559 },
        new double[] { 0.11330, 0.06813, -0.14216, -0.12843, 0.53190, -0.08200, 0.83299 },
        new double[] { 0.06531, 0.02692, -0.11200, -0.30209, 0.51586, -0.19941, 0.77644 },
        new double[] { 0.01565, 0.02477, -0.02849, -0.48968, 0.40969, -0.29007, 0.71290 },
        new double[] { -0.03798, 0.07420, 0.06006, -0.63519, 0.24176, -0.30270, 0.66818 },
        new double[] { -0.09340, 0.12712, 0.12107, -0.71328, 0.09027, -0.24778, 0.64938 },
        new double[] { -0.13184, 0.15562, 0.15780, -0.74224, -0.00085, -0.18150, 0.64509 },
        new double[] { -0.14484, 0.16377, 0.17118, -0.74840, -0.03033, -0.15235, 0.64480 } };
    static readonly double[][] HolB2 = {
        new double[] { -0.27105, -0.28479, 0.08163, -0.03954, 0.20020, -0.38310, 0.90088 },
        new double[] { -0.27995, -0.27946, 0.09469, -0.05405, 0.19567, -0.42114, 0.88399 },
        new double[] { -0.28569, -0.27219, 0.09540, -0.05186, 0.19025, -0.44326, 0.87444 },
        new double[] { -0.29626, -0.25557, 0.09367, -0.04231, 0.17141, -0.47787, 0.86051 },
        new double[] { -0.31138, -0.22545, 0.09641, -0.02902, 0.15172, -0.50953, 0.84647 },
        new double[] { -0.34269, -0.16004, 0.04949, 0.06499, 0.18163, -0.56965, 0.79893 },
        new double[] { -0.36532, -0.03989, -0.03433, 0.22614, 0.19505, -0.63221, 0.71493 },
        new double[] { -0.35527, 0.08381, -0.07101, 0.34845, 0.19895, -0.67671, 0.61730 },
        new double[] { -0.31734, 0.20540, -0.08571, 0.45925, 0.19592, -0.70037, 0.51009 },
        new double[] { -0.24280, 0.32311, -0.08097, -0.56369, -0.17858, 0.70884, -0.38457 },
        new double[] { -0.14045, 0.41667, -0.06025, -0.64354, -0.15023, 0.70672, -0.25265 },
        new double[] { -0.01824, 0.47492, -0.01821, 0.70424, 0.11751, -0.68933, 0.12271 },
        new double[] { 0.10075, 0.49043, 0.03448, 0.74462, 0.08487, -0.66204, 0.00605 },
        new double[] { 0.19498, 0.47480, 0.08305, 0.76744, 0.05688, -0.63261, -0.08713 },
        new double[] { 0.25362, 0.45086, 0.11634, 0.77778, 0.03770, -0.60960, -0.14839 },
        new double[] { 0.27370, 0.43945, 0.12768, 0.78062, 0.03089, -0.60053, -0.17041 },
        new double[] { 0.26143, 0.42902, 0.14654, 0.77814, 0.02030, -0.59893, -0.18808 },
        new double[] { 0.24286, 0.39866, 0.18484, 0.76940, -0.00937, -0.59306, -0.23709 },
        new double[] { 0.24050, 0.34744, 0.21285, 0.75091, -0.05483, -0.58015, -0.31074 },
        new double[] { 0.23984, 0.27836, 0.21122, 0.71853, -0.11230, -0.55688, -0.40124 },
        new double[] { 0.22410, 0.21296, 0.18963, 0.66907, -0.17729, -0.52067, -0.49981 },
        new double[] { 0.20930, 0.15527, 0.15760, -0.60144, 0.24469, 0.47053, 0.59750 },
        new double[] { 0.18848, 0.10129, 0.11105, -0.51737, 0.30944, 0.40768, 0.68584 },
        new double[] { 0.15169, 0.07099, 0.05172, -0.42138, 0.36709, 0.33541, 0.75841 },
        new double[] { 0.11670, 0.07116, -0.00408, -0.32016, 0.41442, 0.25887, 0.81163 },
        new double[] { 0.10156, 0.08694, -0.04294, -0.22167, 0.45003, 0.18403, 0.84526 },
        new double[] { 0.10746, 0.08942, -0.06938, -0.13382, 0.47429, 0.11706, 0.86223 },
        new double[] { 0.11582, 0.07379, -0.09492, -0.06386, 0.48895, 0.06359, 0.86764 },
        new double[] { 0.11863, 0.05383, -0.11617, -0.01799, 0.49640, 0.02847, 0.86744 },
        new double[] { 0.11849, 0.04401, -0.12522, -0.00159, 0.49867, 0.01589, 0.86665 },
        new double[] { 0.13342, 0.08186, -0.12676, 0.02725, 0.49590, 0.03441, 0.86727 },
        new double[] { 0.14637, 0.10226, -0.12889, -0.00177, 0.49869, 0.01578, 0.86664 },
        new double[] { 0.11331, 0.06820, -0.14223, -0.12616, 0.53072, -0.07724, 0.83454 },
        new double[] { 0.06533, 0.02695, -0.11209, -0.30015, 0.51575, -0.19455, 0.77850 },
        new double[] { 0.01567, 0.02476, -0.02858, -0.48845, 0.41073, -0.28516, 0.71512 },
        new double[] { -0.03794, 0.07416, 0.05998, -0.63484, 0.24365, -0.29775, 0.67004 },
        new double[] { -0.09335, 0.12708, 0.12100, -0.71358, 0.09259, -0.24281, 0.65060 },
        new double[] { -0.13178, 0.15559, 0.15773, -0.74287, 0.00160, -0.17651, 0.64575 },
        new double[] { -0.14478, 0.16375, 0.17112, -0.74911, -0.02786, -0.14737, 0.64525 } };
    // (sl35 diag) his left / right hand in Spine3's frame per frame of d2_ / h2_ (offline): the live ones are logged
    // against them every 3 frames, with the gun in his right hand's frame (the hand-over)
    static readonly double[][] DSL2 = {
        new double[] { -0.34300, 0.10492, 0.29137, -0.15094, -0.63721, 0.74723, 0.11325 },
        new double[] { -0.34655, 0.08759, 0.27759, -0.18057, -0.63723, 0.74453, 0.08373 },
        new double[] { -0.34951, 0.03306, 0.24287, -0.24918, -0.64212, 0.72493, -0.00813 },
        new double[] { -0.33160, -0.06027, 0.20445, 0.31052, 0.66510, -0.65940, 0.16252 },
        new double[] { -0.27415, -0.16646, 0.18569, 0.30996, 0.71849, -0.52383, 0.33660 },
        new double[] { -0.19244, -0.23703, 0.19094, 0.23463, 0.79180, -0.33808, 0.45133 },
        new double[] { -0.12569, -0.25810, 0.20240, 0.13076, 0.85501, -0.15917, 0.47595 },
        new double[] { -0.08972, -0.25304, 0.20870, 0.04652, 0.89064, -0.02796, 0.45147 },
        new double[] { -0.09126, -0.22300, 0.19552, 0.02950, 0.89216, 0.00212, 0.45076 },
        new double[] { -0.10274, -0.19313, 0.18791, 0.04642, 0.89065, -0.02777, 0.45146 },
        new double[] { -0.11002, -0.19944, 0.19468, 0.03307, 0.89230, -0.04330, 0.44815 },
        new double[] { -0.12721, -0.20845, 0.21128, -0.00437, 0.89483, -0.08665, 0.43789 },
        new double[] { -0.14752, -0.20538, 0.23163, -0.06179, 0.89282, -0.15261, 0.41925 },
        new double[] { -0.16432, -0.17587, 0.24935, -0.13444, 0.87984, -0.23512, 0.39055 },
        new double[] { -0.17812, -0.11221, 0.26724, -0.21670, 0.85027, -0.32718, 0.35075 },
        new double[] { -0.19302, -0.02667, 0.28507, -0.30222, 0.80071, -0.42123, 0.30014 },
        new double[] { -0.20763, 0.06461, 0.29307, -0.38459, 0.73101, -0.50975, 0.24058 },
        new double[] { -0.22010, 0.14607, 0.28266, -0.45807, 0.64449, -0.58652, 0.17549 },
        new double[] { -0.22910, 0.22102, 0.24350, 0.51869, -0.54754, 0.64748, -0.10928 },
        new double[] { -0.23269, 0.29080, 0.18463, 0.56451, -0.44875, 0.69122, -0.04663 },
        new double[] { -0.22768, 0.33862, 0.12650, 0.59593, -0.35739, 0.71908, 0.00789 },
        new double[] { -0.20372, 0.35644, 0.06494, 0.61509, -0.28265, 0.73432, 0.05049 },
        new double[] { -0.17001, 0.35683, 0.00427, 0.62493, -0.23272, 0.74109, 0.07802 },
        new double[] { -0.15291, 0.35393, -0.02320, 0.62793, -0.21470, 0.74290, 0.08780 },
        new double[] { -0.15796, 0.35290, -0.02037, 0.63836, -0.19299, 0.73930, 0.09318 },
        new double[] { -0.16971, 0.34751, -0.01173, 0.66503, -0.13243, 0.72698, 0.10820 },
        new double[] { -0.18635, 0.33681, 0.00407, 0.69966, -0.03993, 0.70152, 0.12944 },
        new double[] { -0.20543, 0.31950, 0.02731, 0.73286, 0.07647, 0.65855, 0.15291 },
        new double[] { -0.22448, 0.29661, 0.05591, 0.75602, 0.20694, 0.59596, 0.17448 },
        new double[] { -0.24070, 0.27235, 0.08615, 0.76309, 0.34032, 0.51539, 0.19041 },
        new double[] { -0.24077, 0.25235, 0.11658, 0.75777, 0.46767, 0.41157, 0.19411 },
        new double[] { -0.22971, 0.23808, 0.14365, 0.73566, 0.57709, 0.30304, 0.18421 },
        new double[] { -0.21208, 0.23369, 0.16544, 0.69147, 0.67811, 0.18453, 0.16729 },
        new double[] { -0.18859, 0.24133, 0.18768, 0.62629, 0.76653, 0.02878, 0.13914 },
        new double[] { -0.17345, 0.25293, 0.19132, 0.56445, 0.81712, -0.05935, 0.10097 },
        new double[] { -0.16695, 0.25817, 0.17600, 0.53330, 0.83437, -0.07215, 0.11919 },
        new double[] { -0.17746, 0.26457, 0.16677, 0.49941, 0.85164, -0.08100, 0.13689 },
        new double[] { -0.18784, 0.26725, 0.16320, 0.47795, 0.86295, -0.08236, 0.14177 },
        new double[] { -0.21064, 0.26558, 0.16113, 0.44200, 0.88248, -0.06610, 0.14666 } };
    static readonly double[][] DSR2 = {
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.31417, 0.20586, -0.29631, 0.01422, 0.48446, 0.86656, 0.11902 },
        new double[] { -0.28689, 0.24600, -0.28284, 0.04711, 0.43593, 0.88753, 0.14159 },
        new double[] { -0.24263, 0.29407, -0.25377, 0.09124, 0.35472, 0.91503, 0.16903 },
        new double[] { -0.18672, 0.33175, -0.20757, 0.13582, 0.24365, 0.94088, 0.19218 },
        new double[] { -0.12941, 0.34592, -0.15142, 0.17087, 0.11369, 0.95714, 0.20437 },
        new double[] { -0.08101, 0.33584, -0.09827, 0.19113, -0.01687, 0.95994, 0.20421 },
        new double[] { -0.04683, 0.31234, -0.05861, 0.19792, -0.12810, 0.95189, 0.19577 },
        new double[] { -0.02709, 0.29003, -0.03572, 0.19729, -0.20370, 0.94073, 0.18602 },
        new double[] { -0.02051, 0.28075, -0.02829, 0.19601, -0.23141, 0.93543, 0.18165 },
        new double[] { -0.02000, 0.28064, -0.02851, 0.19651, -0.23154, 0.93526, 0.18182 },
        new double[] { -0.01837, 0.28029, -0.02920, 0.19813, -0.23196, 0.93471, 0.18237 },
        new double[] { -0.01546, 0.27963, -0.03045, 0.20100, -0.23274, 0.93371, 0.18335 },
        new double[] { -0.01112, 0.27858, -0.03233, 0.20524, -0.23396, 0.93220, 0.18480 },
        new double[] { -0.00522, 0.27702, -0.03494, 0.21093, -0.23575, 0.93008, 0.18676 },
        new double[] { 0.00237, 0.27480, -0.03839, 0.21812, -0.23825, 0.92727, 0.18927 },
        new double[] { 0.01813, 0.27079, -0.04776, 0.23800, -0.23786, 0.92075, 0.19749 },
        new double[] { 0.03684, 0.26443, -0.05950, 0.26092, -0.23868, 0.91204, 0.20769 },
        new double[] { 0.04866, 0.25881, -0.07906, 0.29291, -0.21691, 0.90624, 0.21420 },
        new double[] { 0.05657, 0.25343, -0.09939, 0.32371, -0.18913, 0.90072, 0.21941 },
        new double[] { 0.05553, 0.25237, -0.11685, 0.34469, -0.15701, 0.89924, 0.21885 },
        new double[] { 0.04088, 0.25109, -0.14963, 0.38079, -0.09548, 0.89643, 0.20568 },
        new double[] { 0.01330, 0.25242, -0.17650, 0.40379, -0.04247, 0.89363, 0.19124 },
        new double[] { -0.00300, 0.25424, -0.18689, 0.41431, -0.02479, 0.89236, 0.17729 },
        new double[] { -0.02881, 0.25940, -0.19720, 0.42570, -0.00829, 0.89128, 0.15596 } };
    static readonly double[][] HSL2 = {
        new double[] { -0.21064, 0.26558, 0.16113, 0.44200, 0.88248, -0.06610, 0.14666 },
        new double[] { -0.18784, 0.26725, 0.16320, 0.47795, 0.86295, -0.08236, 0.14177 },
        new double[] { -0.17746, 0.26457, 0.16677, 0.49941, 0.85164, -0.08100, 0.13689 },
        new double[] { -0.16695, 0.25817, 0.17600, 0.53330, 0.83437, -0.07215, 0.11919 },
        new double[] { -0.17345, 0.25293, 0.19132, 0.56445, 0.81712, -0.05935, 0.10097 },
        new double[] { -0.18859, 0.24133, 0.18768, 0.62629, 0.76653, 0.02878, 0.13914 },
        new double[] { -0.21208, 0.23369, 0.16544, 0.69147, 0.67811, 0.18453, 0.16729 },
        new double[] { -0.22971, 0.23808, 0.14365, 0.73566, 0.57709, 0.30304, 0.18421 },
        new double[] { -0.24077, 0.25235, 0.11658, 0.75777, 0.46767, 0.41157, 0.19411 },
        new double[] { -0.24070, 0.27235, 0.08615, 0.76309, 0.34032, 0.51539, 0.19041 },
        new double[] { -0.22448, 0.29661, 0.05591, 0.75602, 0.20694, 0.59596, 0.17448 },
        new double[] { -0.20543, 0.31950, 0.02731, 0.73286, 0.07647, 0.65855, 0.15291 },
        new double[] { -0.18635, 0.33681, 0.00407, 0.69966, -0.03993, 0.70152, 0.12944 },
        new double[] { -0.16971, 0.34751, -0.01173, 0.66503, -0.13243, 0.72698, 0.10820 },
        new double[] { -0.15796, 0.35290, -0.02037, 0.63836, -0.19299, 0.73930, 0.09318 },
        new double[] { -0.15291, 0.35393, -0.02320, 0.62793, -0.21470, 0.74290, 0.08780 },
        new double[] { -0.17001, 0.35683, 0.00427, 0.62493, -0.23272, 0.74109, 0.07802 },
        new double[] { -0.20372, 0.35644, 0.06494, 0.61509, -0.28265, 0.73432, 0.05049 },
        new double[] { -0.22768, 0.33862, 0.12650, 0.59593, -0.35739, 0.71908, 0.00789 },
        new double[] { -0.23269, 0.29080, 0.18463, 0.56451, -0.44875, 0.69122, -0.04663 },
        new double[] { -0.22910, 0.22102, 0.24350, 0.51869, -0.54754, 0.64748, -0.10928 },
        new double[] { -0.22010, 0.14607, 0.28266, -0.45807, 0.64449, -0.58652, 0.17549 },
        new double[] { -0.20763, 0.06461, 0.29307, -0.38459, 0.73101, -0.50975, 0.24058 },
        new double[] { -0.19302, -0.02667, 0.28507, -0.30222, 0.80071, -0.42123, 0.30014 },
        new double[] { -0.17812, -0.11221, 0.26724, -0.21670, 0.85027, -0.32718, 0.35075 },
        new double[] { -0.16432, -0.17587, 0.24935, -0.13444, 0.87984, -0.23512, 0.39055 },
        new double[] { -0.14752, -0.20538, 0.23163, -0.06179, 0.89282, -0.15261, 0.41925 },
        new double[] { -0.12721, -0.20845, 0.21128, -0.00437, 0.89483, -0.08665, 0.43789 },
        new double[] { -0.11002, -0.19944, 0.19468, 0.03307, 0.89230, -0.04330, 0.44815 },
        new double[] { -0.10274, -0.19313, 0.18791, 0.04642, 0.89065, -0.02777, 0.45146 },
        new double[] { -0.09126, -0.22300, 0.19552, 0.02950, 0.89216, 0.00212, 0.45076 },
        new double[] { -0.08972, -0.25304, 0.20870, 0.04652, 0.89064, -0.02796, 0.45147 },
        new double[] { -0.12569, -0.25810, 0.20240, 0.13076, 0.85501, -0.15917, 0.47595 },
        new double[] { -0.19244, -0.23703, 0.19094, 0.23463, 0.79180, -0.33808, 0.45133 },
        new double[] { -0.27415, -0.16646, 0.18569, 0.30996, 0.71849, -0.52383, 0.33660 },
        new double[] { -0.33160, -0.06027, 0.20445, 0.31052, 0.66510, -0.65940, 0.16252 },
        new double[] { -0.34951, 0.03306, 0.24287, -0.24918, -0.64212, 0.72493, -0.00813 },
        new double[] { -0.34655, 0.08759, 0.27759, -0.18057, -0.63723, 0.74453, 0.08373 },
        new double[] { -0.34300, 0.10492, 0.29137, -0.15094, -0.63721, 0.74723, 0.11325 } };
    static readonly double[][] HSR2 = {
        new double[] { -0.02881, 0.25940, -0.19720, 0.42570, -0.00829, 0.89128, 0.15596 },
        new double[] { -0.00300, 0.25424, -0.18689, 0.41431, -0.02479, 0.89236, 0.17729 },
        new double[] { 0.01330, 0.25242, -0.17650, 0.40379, -0.04247, 0.89363, 0.19124 },
        new double[] { 0.04088, 0.25109, -0.14963, 0.38079, -0.09548, 0.89643, 0.20568 },
        new double[] { 0.05553, 0.25237, -0.11685, 0.34469, -0.15701, 0.89924, 0.21885 },
        new double[] { 0.05657, 0.25343, -0.09939, 0.32371, -0.18913, 0.90072, 0.21941 },
        new double[] { 0.04866, 0.25881, -0.07906, 0.29291, -0.21691, 0.90624, 0.21420 },
        new double[] { 0.03684, 0.26443, -0.05950, 0.26092, -0.23868, 0.91204, 0.20769 },
        new double[] { 0.01813, 0.27079, -0.04776, 0.23800, -0.23786, 0.92075, 0.19749 },
        new double[] { 0.00237, 0.27480, -0.03839, 0.21812, -0.23825, 0.92727, 0.18927 },
        new double[] { -0.00522, 0.27702, -0.03494, 0.21093, -0.23575, 0.93008, 0.18676 },
        new double[] { -0.01112, 0.27858, -0.03233, 0.20524, -0.23396, 0.93220, 0.18480 },
        new double[] { -0.01546, 0.27963, -0.03045, 0.20100, -0.23274, 0.93371, 0.18335 },
        new double[] { -0.01837, 0.28029, -0.02920, 0.19813, -0.23196, 0.93471, 0.18237 },
        new double[] { -0.02000, 0.28064, -0.02851, 0.19651, -0.23154, 0.93526, 0.18182 },
        new double[] { -0.02051, 0.28075, -0.02829, 0.19601, -0.23141, 0.93543, 0.18165 },
        new double[] { -0.02709, 0.29003, -0.03572, 0.19729, -0.20370, 0.94073, 0.18602 },
        new double[] { -0.04683, 0.31234, -0.05861, 0.19792, -0.12810, 0.95189, 0.19577 },
        new double[] { -0.08101, 0.33584, -0.09827, 0.19113, -0.01687, 0.95994, 0.20421 },
        new double[] { -0.12941, 0.34592, -0.15142, 0.17087, 0.11369, 0.95714, 0.20437 },
        new double[] { -0.18672, 0.33175, -0.20757, 0.13582, 0.24365, 0.94088, 0.19218 },
        new double[] { -0.24263, 0.29407, -0.25377, 0.09124, 0.35472, 0.91503, 0.16903 },
        new double[] { -0.28689, 0.24600, -0.28284, 0.04711, 0.43593, 0.88753, 0.14159 },
        new double[] { -0.31417, 0.20586, -0.29631, 0.01422, 0.48446, 0.86656, 0.11902 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 },
        new double[] { -0.32345, 0.18975, -0.29986, 0.00160, 0.50091, 0.85848, 0.10994 } };
    GTA.Object drSpine; int drDiag;
    void Diag2(string what, double f, double[][] tl, double[][] tr, double[] HL, double[] H)
    {
        if (f < drDiag || drSpine == null || !drSpine.Exists() || drCopy == null || !drCopy.Exists()) return;
        drDiag = (int)Math.Floor(f) + 3;
        try
        {
            double[] S = ObjFrame(drSpine), l = TRel(S, HL), r = TRel(S, H), ol = TabAt(tl, f), orr = TabAt(tr, f);
            Log(what + " diag f" + F(f) + " L " + TS(l) + " (offline " + TS(ol) + ": " + Dev(l, ol) + ") R " + TS(r) + " (offline " + TS(orr) + ": " + Dev(r, orr)
                + ") gun in R " + TS(TRel(H, ObjFrame(drCopy))) + " weapon " + CurrentInHand(lastPed));
        }
        catch (Exception ex) { Log(what + " diag: " + ex.Message); }
    }
    static string Dev(double[] a, double[] b)
    {
        double d = Math.Sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
        double c = Math.Min(1.0, Math.Abs(a[3] * b[3] + a[4] * b[4] + a[5] * b[5] + a[6] * b[6]));
        return F(d * 100) + " cm " + F(2 * Math.Acos(c) * 180 / Math.PI) + " deg";
    }
    static readonly double[] TZero = { 0, 0, 0, 0, 0, 0, 1 };
    bool drL, drOnR, drOnL; GTA.Object drHandL; double[] drX0; double drXAt;
    // (sl35) Back2 runs unarmed till u2_ starts (then the weapon is selected: its own unholster ends with u2_) - selected through
    // our clip the game pulled his left hand onto the weapon in his right hand (sl35: 103-107 deg off at the hand-over)
    bool drSel, drSelChk; double drSelAt;
    // (sl38) the clip's time if it plays ('-' if not)
    string AnimT(Ped me, string d, string c)
    {
        if (!Playing(me, d, c)) return "-";
        try { GTA.Native.Pointer p = typeof(float); Function.Call("GET_CHAR_ANIM_CURRENT_TIME", me, d, c, p); return F((float)p); } catch { return "?"; }
    }
    // (sl38) a second after a Back2 draw: his hands (Spine3 frame) and what plays, every frame (sl37: the gun swung out
    // from his body for ~6 frames after u2_ ended)
    GTA.Object tlH, tlL, tlS; double tlAt = -2; string tlDict, tlU;
    // (sl39) u2_'s slow fade-out after a Back2 draw: cut at once if he aims / gets busy / switches again
    // (sl40) after a Back2 draw u2_ is held on its last frame (= the rifle idle's first) till his body has switched to the
    // weapon's idle under it (0.35 s after that idle starts, at most 0.8 s), then let go; at once if he aims / gets busy
    string drOutU; double drOutAt, drOutIdle, lastNow; bool drOutHold; bool DrawDiag = false;      /* (release) the draw timeline logs: DrawDiag = 1 in VISling.ini */
    void OutStep(Ped me, int cur, double now, string why)
    {
        if (!Playing(me, DrawDict, drOutU)) { if (drOutHold) Log("draw: u2_ ended by itself at +" + F(now - drOutAt)); drOutU = null; return; }
        if (!drOutHold) { if (now - drOutAt > 3.0) drOutU = null; return; }
        string w = why.Length > 0 ? why : (Aiming(me) ? "aiming" : (cur != handType ? "weapon " + cur : NotFree(me)));
        bool idle = Playing(me, "move_rifle", "idle") || Playing(me, "move_rifle", "walk") || Playing(me, "move_rifle", "run");
        if (idle && drOutIdle < 0) { drOutIdle = now; Log("draw: his body on the rifle idle at +" + F(now - drOutAt) + " (u2_ held)"); }
        if (w.Length == 0 && !(drOutIdle >= 0 && now - drOutIdle > 0.35) && now - drOutAt < 0.8) return;
        try { Function.Call("CLEAR_CHAR_SECONDARY_TASK", me); } catch { }
        drOutHold = false;
        Log("draw: u2_ let go at +" + F(now - drOutAt) + (w.Length > 0 ? " (" + w + ")" : drOutIdle < 0 ? " (no rifle idle yet)" : ""));
    }
    void TailStep(Ped me, double now)
    {
        if (tlAt == -1) tlAt = now;
        double t = now - tlAt;
        if (t > 1.6 || tlH == null || !tlH.Exists() || tlL == null || !tlL.Exists() || tlS == null || !tlS.Exists())
        { DelObj(tlH); DelObj(tlL); DelObj(tlS); tlH = null; tlL = null; tlS = null; tlAt = -2; return; }
        try
        {
            double[] S = ObjFrame(tlS);
            Log("tail +" + F(t) + " ours " + AnimT(me, DrawDict, tlU) + " unholster " + AnimT(me, tlDict, "unholster") + " idle " + AnimT(me, "move_rifle", "idle")
                + " R " + TS(TRel(S, ObjFrame(tlH))) + " L " + TS(TRel(S, ObjFrame(tlL))));
        }
        catch (Exception ex) { Log("tail: " + ex.Message); DelObj(tlH); DelObj(tlL); DelObj(tlS); tlH = null; tlL = null; tlS = null; tlAt = -2; }
    }
    // A then D in A's frame / A's inverse then B (pos + quat)
    static double[] TComp(double[] A, double[] D)
    {
        double[] R = VISlingMath.QToM(A[3], A[4], A[5], A[6]), d = VISlingMath.MulV(R, new double[] { D[0], D[1], D[2] });
        return T7(new double[] { A[0] + d[0], A[1] + d[1], A[2] + d[2] }, QMul(Q7(A), Q7(D)));
    }
    static double[] TInvComp(double[] A, double[] B)
    {
        double[] Rt = VISlingMath.Tr(VISlingMath.QToM(A[3], A[4], A[5], A[6])), p = VISlingMath.MulV(Rt, new double[] { B[0] - A[0], B[1] - A[1], B[2] - A[2] });
        return T7(p, QMul(new double[] { -A[3], -A[4], -A[5], A[6] }, Q7(B)));
    }
    // (sl35) the tables hold the AK's grip: another gun sits in his right hand by its own (the pump 9 cm further along), so
    // in his left hand it is moved by the same step in its own frame - the right hand then takes it exactly by its grip
    double[] GripDelta(Gun g) { double[] t = GripOf(g); return t != null ? TInvComp(GripDefault, t) : TZero; }
    double[] GripOf(Gun g) { double[] t; if (gripOf.TryGetValue(g.model, out t)) return t; if (GripKnown.TryGetValue(g.mname, out t)) return t; return null; }
    bool Back2Ok(Gun g) { return DictOf(g.type) != "gun@rocket"; }      // the RPG rides his shoulder: no hand-over clips
    bool HasDraw(Gun g) { return g != null && (g.at == 0 || (g.at == 1 && Back2Ok(g))); }      // (heavy3 undone, dr2 2026-12-03) the right-shoulder reach on the RPG across his back flew it from his left hip to his right hand for ~5 frames (draw) and back (holster): no clip fits Back3 yet - the game's own unholster / holster, a clean swap
    static readonly Dictionary<string, bool> DrawClips = MakeSet(new string[] { "iv_ak47", "iv_shotgun", "iv_baretta", "iv_rifle", "iv_rocket", "e1_ak47", "e1_shotgun", "e1_baretta", "e1_rifle", "e1_rocket", "e1_grnde_launch", "e1_test_gun", "e1_sawnoff", "e2_ak47", "e2_shotgun", "e2_baretta", "e2_rifle", "e2_rocket", "e2_grnde_launch", "e2_test_gun", "e2_sawnoff", "e2_aa12", "e2_m249", "e2_dsr1" });
    static Dictionary<string, bool> MakeSet(string[] a) { Dictionary<string, bool> d = new Dictionary<string, bool>(); foreach (string x in a) d[x] = true; return d; }
    int drSt, drTo; Gun drG; double drAt; string drGame = "", drClip = "", drU = "", drK = "";      // drU / drK: the weapon's own unholster / holster copied as ours (the game plays its own instance from the switch)      // drSt: 1 our draw, 2 the weapon's unholster, 3 the weapon's holster, 4 our holster
    GTA.Object drCopy, drHand, gwProbe; bool drBackVis = true, drCopyOn, drHasA0; int drCopyModel, drSpeedSet; double[] drA0;
    int handType = -99; double gwAt = -1; int gwModel;
    readonly Dictionary<int, double[]> gripOf = new Dictionary<int, double[]>();      // weapon model -> the gun in his hand (pos + quat), measured
    readonly Dictionary<int, bool> gripTried = new Dictionary<int, bool>();
    // (sl41) the first draw of a gun each session used the AK's grip till the gun had been in his hands once: the pump
    // jumped 7-9 cm in his hand when the game's own weapon took over. Grips measured are saved (scripts\VISling.grips) and
    // read at start; still measured again once per session (a weapon mod may change the model); the ones measured in our
    // tests are built in for a fresh install
    readonly Dictionary<int, bool> gripFresh = new Dictionary<int, bool>();
    // (sl45) every weapon's grip from its model's own gun_grip bone (the game attaches the gun by it: sling\gun_grips.py,
    // = the 9 measured in game to 0.1 cm) - TLAD's street sweeper / sawn-off were held by the AK's, 30 cm off
    static readonly Dictionary<string, double[]> GripKnown = new Dictionary<string, double[]> {
        { "rpg", new double[] { 0.1099, -0.0162, -0.0196, 0.0691, -0.0149, 0.0221, 0.9973 } },
        { "w_ak47", new double[] { 0.3063, 0.0291, -0.0385, 0.0752, 0.0404, 0.0037, 0.9963 } },
        { "w_bat", new double[] { -0.0242, -0.0001, -0.1257, 0.0318, 0.0625, 0.0315, 0.9970 } },
        { "w_cue", new double[] { 0.0000, 0.0000, 0.0000, 0.0000, -0.0000, -0.0000, 1.0000 } },
        { "w_e1_cue", new double[] { 0.0000, 0.0000, 0.0000, 0.0000, -0.0000, -0.0000, 1.0000 } },
        { "w_e1_cuehalf", new double[] { -0.0134, 0.0077, -0.1259, 0.0318, 0.0625, 0.0315, 0.9970 } },
        { "w_e1_cz75", new double[] { 0.0543, -0.0032, -0.0077, 0.0982, 0.0269, 0.0027, 0.9948 } },
        { "w_e1_glauncher", new double[] { 0.0863, -0.0027, 0.0427, 0.0982, 0.0269, 0.0027, 0.9948 } },
        { "w_e1_pipebomb", new double[] { 0.1018, 0.0368, -0.0855, 0.1234, -0.0235, 0.2761, 0.9529 } },
        { "w_e1_sawnoff", new double[] { -0.0057, -0.0252, -0.0000, -0.0000, -0.0000, -0.0000, 1.0000 } },
        { "w_e1_sweeper", new double[] { 0.0062, -0.0016, -0.0045, -0.0000, -0.0000, -0.0000, 1.0000 } },
        { "w_e2_44amag", new double[] { -0.0032, -0.0095, -0.0073, 0.1032, 0.0434, -0.0066, 0.9937 } },
        { "w_e2_aa12", new double[] { 0.1184, 0.0104, 0.0123, 0.1006, 0.0486, 0.0194, 0.9936 } },
        { "w_e2_aa12_exp", new double[] { 0.1184, 0.0104, 0.0123, 0.1006, 0.0486, 0.0194, 0.9936 } },
        { "w_e2_dsr1", new double[] { 0.2439, 0.0222, -0.0246, 0.1026, 0.0588, 0.0061, 0.9930 } },
        { "w_e2_eagle", new double[] { 0.1509, 0.0010, 0.0169, 0.1134, 0.0174, 0.0020, 0.9934 } },
        { "w_e2_glauncher", new double[] { 0.1132, 0.0151, 0.0441, 0.1365, 0.0507, -0.0109, 0.9893 } },
        { "w_e2_m249", new double[] { 0.1103, 0.0059, 0.0474, 0.1110, 0.0379, 0.0170, 0.9930 } },
        { "w_e2_p90", new double[] { 0.0158, 0.0041, 0.0455, 0.2329, 0.0551, 0.0127, 0.9708 } },
        { "w_e2_stickybomb", new double[] { 0.1065, 0.0096, -0.0225, 0.0385, 0.0511, -0.0031, 0.9979 } },
        { "w_e2_uzi", new double[] { 0.1368, 0.0114, 0.0132, 0.0385, 0.0511, -0.0031, 0.9979 } },
        { "w_eagle", new double[] { 0.1333, -0.0041, 0.0130, 0.1134, 0.0174, 0.0020, 0.9934 } },
        { "w_glock", new double[] { 0.1442, 0.0142, 0.0126, 0.1134, 0.0174, 0.0020, 0.9934 } },
        { "w_grenade", new double[] { 0.0966, 0.0239, 0.0063, 0.2467, 0.0128, 0.2768, 0.9286 } },
        { "w_knife", new double[] { 0.0361, -0.0028, 0.0370, 0.0639, 0.2480, 0.0318, 0.9661 } },
        { "w_m4", new double[] { 0.2444, 0.0351, -0.0474, 0.0385, 0.0511, -0.0031, 0.9979 } },
        { "w_molotov", new double[] { 0.0000, 0.0000, 0.0000, -0.0000, -0.0000, -0.0000, 1.0000 } },
        { "w_mp5", new double[] { 0.0209, -0.0056, -0.0144, 0.0751, -0.0071, 0.0004, 0.9972 } },
        { "w_psg1", new double[] { 0.2526, 0.0103, 0.0134, 0.0820, 0.0412, -0.0053, 0.9958 } },
        { "w_pumpshot", new double[] { 0.1184, 0.0145, 0.0149, 0.0481, 0.0351, 0.0048, 0.9982 } },
        { "w_rifle", new double[] { 0.3639, 0.0076, 0.0255, 0.0982, 0.0269, 0.0027, 0.9948 } },
        { "w_shotgun", new double[] { 0.4005, 0.0181, -0.0017, 0.0346, 0.0398, 0.0057, 0.9986 } },
        { "w_uzi", new double[] { 0.1315, 0.0091, 0.0204, 0.1365, 0.0439, 0.0578, 0.9880 } } };
    // (sl41) the first switch of a session went straight to his hands ("clips not loaded": the clips were only asked for at
    // the switch): the draw clips and every carried long gun's own are asked for once a second
    double preAt = -9;
    void Preload(double now)
    {
        if (now - preAt < 1.0) return;
        preAt = now;
        HaveAnims(DrawDict);
        foreach (Gun g in guns.Values) if (HasDraw(g)) HaveAnims(DictOf(g.type));
    }
    string gripFile;
    void LoadGrips()
    {
        gripFile = Path.Combine(dir, "scripts\\VISling.grips");
        try
        {
            if (!File.Exists(gripFile)) return;
            foreach (string ln in File.ReadAllLines(gripFile))
            {
                string[] a = ln.Trim().Split(new char[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
                if (a.Length < 9 || a[0].StartsWith("#")) continue;
                int m; if (!int.TryParse(a[0], NumberStyles.Integer, CultureInfo.InvariantCulture, out m)) continue;
                double[] t = new double[7]; bool ok = true;
                for (int i = 0; i < 7; i++) ok &= double.TryParse(a[2 + i], NumberStyles.Float, CultureInfo.InvariantCulture, out t[i]);
                if (ok) gripOf[m] = t;
            }
            Log("grip: " + gripOf.Count + " saved grips read");
        }
        catch (Exception ex) { Log("grip load: " + ex.Message); }
    }
    void SaveGrips()
    {
        try
        {
            StringBuilder sb = new StringBuilder("# VI Sling: the grip the game holds each gun by (model hash, name, pos, quat) - measured in game, delete to measure again\r\n");
            foreach (KeyValuePair<int, double[]> kv in gripOf)
            {
                string nm = "?"; foreach (Gun h in guns.Values) if (h.model == kv.Key) nm = h.mname;
                sb.Append(kv.Key.ToString(CultureInfo.InvariantCulture)).Append(' ').Append(nm);
                foreach (double v in kv.Value) sb.Append(' ').Append(v.ToString("0.00000", CultureInfo.InvariantCulture));
                sb.Append("\r\n");
            }
            File.WriteAllText(gripFile, sb.ToString());
        }
        catch (Exception ex) { Log("grip save: " + ex.Message); }
    }

    // the weapon's own animation dict (WeaponInfo.xml <anim group>), per episode
    string DictOf(int t)
    {
        switch (t)
        {
            case 10: return "gun@shotgun"; case 11: return "gun@baretta"; case 14: case 15: return "gun@ak47";
            case 16: case 17: return "gun@rifle"; case 18: return "gun@rocket";
        }
        if (episode == 1) { if (t == 21) return "gun@grnde_launch"; if (t == 22) return "gun@test_gun"; if (t == 26) return "gun@sawnoff"; }
        if (episode == 2) { if (t == 21) return "gun@grnde_launch"; if (t == 30 || t == 31) return "gun@aa12"; if (t == 34) return "gun@m249"; if (t == 35) return "gun@dsr1"; if (t == 37 || t == 40) return "gun@rocket"; }
        return "gun@ak47";
    }
    string EpTag() { return episode == 1 ? "e1" : episode == 2 ? "e2" : "iv"; }
    string ClipOf(string kind, string dict)
    {
        string k = EpTag() + "_" + dict.Substring(4).ToLowerInvariant();
        if (!DrawClips.ContainsKey(k)) k = EpTag() + "_ak47";
        return kind + "_" + k;
    }
    Gun GunOfType(int t) { foreach (Gun g in guns.Values) if (g.type == t) return g; return null; }
    bool Aiming(Ped me) { try { return Game.isGameKeyPressed(GameKey.Aim) || Function.Call<bool>("IS_CHAR_SHOOTING", me); } catch { return false; } }
    string NotFree(Ped me)
    {
        try
        {
            if (me.isInVehicle() || Function.Call<bool>("IS_CHAR_GETTING_IN_TO_A_CAR", me)) return "vehicle";
            if (Function.Call<bool>("IS_CHAR_SWIMMING", me)) return "water";
            if (Function.Call<bool>("IS_PED_RAGDOLL", me) || Function.Call<bool>("IS_CHAR_GETTING_UP", me)) return "ragdoll";
            if (Function.Call<bool>("IS_CHAR_IN_AIR", me)) return "in the air";
        }
        catch { }
        return "";
    }
    bool HaveAnims(string d) { try { Function.Call("REQUEST_ANIMS", d); return Function.Call<bool>("HAVE_ANIMS_LOADED", d); } catch { return false; } }
    bool Playing(Ped me, string d, string c) { try { return Function.Call<bool>("IS_CHAR_PLAYING_ANIM", me, d, c); } catch { return false; } }
    void Play(Ped me, string d, string c, bool hold)
    {
        try { Function.Call("TASK_PLAY_ANIM_SECONDARY_UPPER_BODY", me, c, d, 8.0f, 0, 0, 0, hold ? 1 : 0, -1); } catch (Exception ex) { Log("draw: play " + d + "/" + c + ": " + ex.Message); }
        drSpeedSet = 0;
    }
    // the clip's phase 0..1 (the game's clock if it plays, else ours)
    double Phase(Ped me, string d, string c, double dur, double speed, double now)
    {
        double clock = Math.Min(1.0, (now - drAt) * speed / dur);
        if (Playing(me, d, c))
        {
            if (speed != 1.0 && drSpeedSet < 2) { try { Function.Call("SET_CHAR_ANIM_SPEED", me, d, c, (float)speed); } catch { } drSpeedSet++; }
            try { GTA.Native.Pointer p = typeof(float); Function.Call("GET_CHAR_ANIM_CURRENT_TIME", me, d, c, p); double v = (float)p; if (v > 0.001 || clock < 0.25) return v; } catch { }
        }
        return clock;
    }
    void WeaponVisible(Ped me, bool v) { try { Function.Call("SET_CHAR_CURRENT_WEAPON_VISIBLE", me, v); } catch { } }
    GTA.Object NewProbe(Ped me, int bone)
    {
        GTA.Object po = null;
        try { po = World.CreateObject(new Model(strapModel), me.Position + new Vector3(0f, 0f, -8f)); } catch { }
        if (po == null || !po.Exists()) return null;
        try { po.Collision = false; po.Visible = false; } catch { }
        try { Function.Call("ATTACH_OBJECT_TO_PED", po, me, bone, 0f, 0f, 0f, 0f, 0f, 0f, 0); } catch { }
        return po;
    }
    bool MakeCopy(Gun g)
    {
        if (drCopy != null && drCopy.Exists() && drCopyModel == g.model) return true;
        DelObj(drCopy); drCopy = null;
        try
        {
            Function.Call("REQUEST_MODEL", g.model);
            if (!Function.Call<bool>("HAS_MODEL_LOADED", g.model)) return false;
            GTA.Object o = World.CreateObject(new Model(g.model), lastPed.Position + new Vector3(0f, 0f, -8f));
            if (o == null || !o.Exists()) return false;
            try { o.Collision = false; Function.Call("SET_OBJECT_COLLISION", o, false); o.Visible = false; } catch { }
            drCopy = o; drCopyModel = g.model; return true;
        }
        catch { return false; }
    }
    void CopyOff()
    {
        if (drCopy != null) { try { if (drCopy.Exists()) { drCopy.Visible = false; Function.Call("DETACH_OBJECT", drCopy, false); } } catch { } }
        drCopyOn = false;
    }
    // an object's frame in the world: origin + its axes (row-major 3x3, columns = its x, y, z)
    static double[] ObjFrame(GTA.Object o)
    {
        double[][] pt = new double[4][];
        for (int i = 0; i < 4; i++)
        {
            GTA.Native.Pointer x = typeof(float), y = typeof(float), z = typeof(float);
            Function.Call("GET_OFFSET_FROM_OBJECT_IN_WORLD_COORDS", o, i == 1 ? 1f : 0f, i == 2 ? 1f : 0f, i == 3 ? 1f : 0f, x, y, z);
            pt[i] = new double[] { (float)x, (float)y, (float)z };
        }
        double[] ax = VISlingMath.Norm(VISlingMath.Sub(pt[1], pt[0])), ay0 = VISlingMath.Sub(pt[2], pt[0]);
        double[] ay = VISlingMath.Norm(VISlingMath.Sub(ay0, VISlingMath.Scale(ax, Dot3(ax, ay0)))), az = Cr(ax, ay);
        double[] R = VISlingMath.Cols(ax, ay, az);
        return new double[] { pt[0][0], pt[0][1], pt[0][2], R[0], R[1], R[2], R[3], R[4], R[5], R[6], R[7], R[8] };
    }
    static double Dot3(double[] a, double[] b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    static double[] FR(double[] f) { return new double[] { f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[10], f[11] }; }
    // B's frame in A's: pos + quat
    static double[] TRel(double[] A, double[] B)
    {
        double[] RA = FR(A), RAt = VISlingMath.Tr(RA);
        double[] p = VISlingMath.MulV(RAt, new double[] { B[0] - A[0], B[1] - A[1], B[2] - A[2] });
        double[] q = MToQ(VISlingMath.Mul(RAt, FR(B)));
        return new double[] { p[0], p[1], p[2], q[0], q[1], q[2], q[3] };
    }
    static double[] MToQ(double[] m)
    {
        double t = m[0] + m[4] + m[8], x, y, z, w, k;
        if (t > 0) { k = Math.Sqrt(t + 1) * 2; w = 0.25 * k; x = (m[7] - m[5]) / k; y = (m[2] - m[6]) / k; z = (m[3] - m[1]) / k; }
        else if (m[0] > m[4] && m[0] > m[8]) { k = Math.Sqrt(1 + m[0] - m[4] - m[8]) * 2; w = (m[7] - m[5]) / k; x = 0.25 * k; y = (m[1] + m[3]) / k; z = (m[2] + m[6]) / k; }
        else if (m[4] > m[8]) { k = Math.Sqrt(1 + m[4] - m[0] - m[8]) * 2; w = (m[2] - m[6]) / k; x = (m[1] + m[3]) / k; y = 0.25 * k; z = (m[5] + m[7]) / k; }
        else { k = Math.Sqrt(1 + m[8] - m[0] - m[4]) * 2; w = (m[3] - m[1]) / k; x = (m[2] + m[6]) / k; y = (m[5] + m[7]) / k; z = 0.25 * k; }
        double l = Math.Sqrt(x * x + y * y + z * z + w * w); return new double[] { x / l, y / l, z / l, w / l };
    }
    static double[] QMul(double[] a, double[] b)
    {
        return new double[] { a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                              a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2] };
    }
    static double[] QSlerp(double[] a, double[] b, double t)
    {
        double d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], sg = 1;
        if (d < 0) { d = -d; sg = -1; }
        double k0 = 1 - t, k1 = t;
        if (d < 0.9995) { double th = Math.Acos(d), sn = Math.Sin(th); k0 = Math.Sin((1 - t) * th) / sn; k1 = Math.Sin(t * th) / sn; }
        double[] q = new double[4]; for (int i = 0; i < 4; i++) q[i] = k0 * a[i] + k1 * sg * b[i];
        double l = Math.Sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]); for (int i = 0; i < 4; i++) q[i] /= l;
        return q;
    }
    static double[] Q7(double[] t) { return new double[] { t[3], t[4], t[5], t[6] }; }
    static double[] T7(double[] p, double[] q) { return new double[] { p[0], p[1], p[2], q[0], q[1], q[2], q[3] }; }
    // A - B: the step from B to A (pos in his hand's frame, turn in the gun's)
    static double[] TDiff(double[] A, double[] B) { double[] qb = Q7(B); return T7(new double[] { A[0] - B[0], A[1] - B[1], A[2] - B[2] }, QMul(new double[] { -qb[0], -qb[1], -qb[2], qb[3] }, Q7(A))); }
    static double[] TAdd(double[] B, double[] D) { return T7(new double[] { B[0] + D[0], B[1] + D[1], B[2] + D[2] }, QMul(Q7(B), Q7(D))); }
    static double[] TLerp(double[] A, double[] B, double w) { return T7(new double[] { A[0] + (B[0] - A[0]) * w, A[1] + (B[1] - A[1]) * w, A[2] + (B[2] - A[2]) * w }, QSlerp(Q7(A), Q7(B), w)); }
    static double[] TabAt(double[][] tab, double f)
    {
        int i = (int)Math.Floor(f); if (i < 0) return tab[0]; if (i >= tab.Length - 1) return tab[tab.Length - 1];
        return TLerp(tab[i], tab[i + 1], f - i);
    }
    static double Ease(double t) { t = Math.Max(0, Math.Min(1, t)); return t * t * (3 - 2 * t); }
    double[] GripFor(Gun g) { return GripOf(g) ?? GripDefault; }
    void AttachHand(Ped me, GTA.Object o, double[] T) { AttachHand(me, o, T, 1232); }
    void AttachHand(Ped me, GTA.Object o, double[] T, int bone)
    {
        double[] R = VISlingMath.QToM(T[3], T[4], T[5], T[6]);
        double[] off = { T[0], T[1], T[2] };
        if (offMode == 2) off = VISlingMath.MulV(VISlingMath.Tr(R), off);
        double[] r = VISlingMath.Decompose(order, sign, R);
        try { Function.Call("DETACH_OBJECT", o, false); } catch { }
        try { Function.Call("ATTACH_OBJECT_TO_PED", o, me, bone, (float)off[0], (float)off[1], (float)off[2], (float)r[0], (float)r[1], (float)r[2], 0); } catch { }
    }
    // the game's own weapon object in his hand (not ours)
    GTA.Object GameWeapon(Ped me, Gun g)
    {
        try
        {
            foreach (GTA.Object o in World.GetAllObjects(new Model(g.model)))
            {
                if (o == null || !o.Exists() || (o.Position - me.Position).Length() > 2.5f) continue;
                if (o == g.obj || o == drCopy) continue;
                bool mine = false; foreach (Gun h in guns.Values) if (h.obj != null && h.obj == o) mine = true;
                if (!mine) return o;
            }
        }
        catch { }
        return null;
    }
    static string TS(double[] t) { return F(t[0]) + " " + F(t[1]) + " " + F(t[2]) + " q " + F(t[3]) + " " + F(t[4]) + " " + F(t[5]) + " " + F(t[6]); }

    void DrawTick(Ped me, int cur, double now, string why)
    {
        lastNow = now;
        if (tlAt > -2) TailStep(me, now);
        if (drOutU != null && drSt == 0) OutStep(me, cur, now, why);
        if (drSt != 0) { DrawStep(me, cur, now, why); return; }
        if (DrawAnims && offMode != 1) Preload(now);
        if (handType == -99 || !DrawAnims || !calDone || offMode == 1) { handType = cur; GripWatch(me, now); return; }
        if (cur == handType) { GripWatch(me, now); return; }
        Gun from = handType > 0 ? GunOfType(handType) : null, to = cur > 0 ? GunOfType(cur) : null;
        string nf = why.Length > 0 ? why : NotFree(me); if (nf.Length == 0 && Aiming(me)) nf = "aiming";
        bool can = nf.Length == 0 && HaveAnims(DrawDict) && StrapReady(now);
        if (HasDraw(from) && from.obj != null && from.obj.Exists() && can && HolsterStart(me, from, cur, now)) return;
        handType = -1;
        if (HasDraw(to) && to.obj != null && to.obj.Exists() && to.shown && can && DrawStart(me, to, now)) return;
        if (HasDraw(to) && DrawAnims && !can) Log("draw: " + WName(cur) + " straight to his hands (" + (nf.Length > 0 ? nf : "clips not loaded") + ")");
        handType = cur;
    }
    bool DrawStart(Ped me, Gun g, double now)
    {
        bool left = g.at == 1;
        string dict = DictOf(g.type), clip = ClipOf(left ? "d2" : "d", dict);
        if (!HaveAnims(dict) || !MakeCopy(g)) return false;
        DelObj(drHand); drHand = NewProbe(me, 1232); if (drHand == null) return false;
        DelObj(drHandL); drHandL = null;
        if (left) { drHandL = NewProbe(me, 1219); if (drHandL == null) return false; }
        DelObj(drSpine); drSpine = left ? NewProbe(me, 13985) : null; drDiag = 0;
        drL = left; drOnR = false; drOnL = false;
        drG = g; drGame = dict; drClip = clip; HoldShiftOf(clip, left); drU = ClipOf(left ? "u2" : "u", dict); drSt = 1; drAt = now; drBackVis = true; drHasA0 = false; drCopyOn = false; drTo = g.type; gsN = 0;
        drSel = false; drSelChk = false;
        if (DrawHide == 1 || left) { try { Function.Call("SET_CURRENT_CHAR_WEAPON", me, 0, true); } catch { } }
        WeaponVisible(me, false);
        Play(me, DrawDict, clip, true);
        Log("draw: " + WName(g.type) + " off his back (" + DrawDict + "/" + clip + ", then " + drU + " = " + dict + "/unholster)");
        return true;
    }
    bool HolsterStart(Ped me, Gun g, int to, double now)
    {
        bool left = g.at == 1;
        string dict = DictOf(g.type), clip = ClipOf(left ? "h2" : "h", dict);
        if (!HaveAnims(dict) || !MakeCopy(g)) return false;
        DelObj(drHand); drHand = NewProbe(me, 1232); if (drHand == null) return false;
        DelObj(drHandL); drHandL = null;
        if (left) { drHandL = NewProbe(me, 1219); if (drHandL == null) return false; }
        DelObj(drSpine); drSpine = left ? NewProbe(me, 13985) : null; drDiag = 0;
        drL = left; drOnR = false; drOnL = false;
        drG = g; drGame = dict; drClip = clip; HoldShiftOf(clip, left); drK = ClipOf("k", dict); drSt = 3; drAt = now; drBackVis = false; drTo = to;
        if (left)      // (sl35) Back2: the draw reversed - k2_ (his right hand lowers it, his left rolls onto the receiver), h2_
        {
            drK = ClipOf("k2", dict);
            if (to != 0) { try { Function.Call("SET_CURRENT_CHAR_WEAPON", me, 0, true); } catch { } }
            WeaponVisible(me, false);
            AttachHand(me, drCopy, GripFor(g)); try { drCopy.Visible = true; } catch { } drCopyOn = true;
            StrapHide(g);
            Play(me, DrawDict, drK, true);
            Log("holster: " + WName(g.type) + " (" + DrawDict + "/" + drK + " + " + clip + ", his left hand puts it back)" + (gripOf.ContainsKey(g.model) ? "" : " - its grip not measured, the AK's"));
            return true;
        }
        if (DrawHide == 1 && to != 0) { try { Function.Call("SET_CURRENT_CHAR_WEAPON", me, 0, true); } catch { } }
        WeaponVisible(me, false);
        AttachHand(me, drCopy, GripFor(g)); try { drCopy.Visible = true; } catch { } drCopyOn = true;
        StrapHide(g);
        Play(me, DrawDict, drK, true);
        Log("holster: " + WName(g.type) + " (" + drK + " = " + dict + "/holster, then " + DrawDict + "/" + clip + ")" + (gripOf.ContainsKey(g.model) ? "" : " - its grip not measured, the AK's"));
        return true;
    }
    void DrawStep(Ped me, int cur, double now, string why)
    {
        bool drawing = drSt <= 2;
        string stop = "";
        if (drG == null || drG.obj == null || !drG.obj.Exists() || drCopy == null || !drCopy.Exists() || drHand == null || !drHand.Exists()
            || (drL && (drHandL == null || !drHandL.Exists()))) stop = "lost an object";
        else if (why.Length > 0) stop = why;
        else if (drawing && cur != drG.type && !((DrawHide == 1 || drL) && cur == 0)) stop = "weapon changed to " + cur;
        else if (!drawing && cur == drG.type) stop = "selected again";
        else if (Aiming(me)) stop = "aiming";
        else { string nf = NotFree(me); if (nf.Length > 0) stop = nf; }
        if (now - drAt > 4) stop = "took too long";
        if (stop.Length > 0) { DrawAbort(me, cur, stop); return; }
        if (drSt != 3 || cur != 0) WeaponVisible(me, false);
        double[] H = ObjFrame(drHand);
        bool hOk = Math.Abs(H[0] - me.Position.X) < 2 && Math.Abs(H[1] - me.Position.Y) < 2 && Math.Abs(H[2] - me.Position.Z) < 2.5;
        if (drL && drSt <= 2) { DrawStep1L(me, now, H, hOk); return; }
        if (drL && drSt >= 3) { HolsterStep4L(me, now); return; }
        if (drSt == 1)
        {
            double f = Phase(me, DrawDict, drClip, (DN - 1) / 30.0, DrawSpeed, now) * (DN - 1);
            if (f >= DGrab && !drHasA0 && hOk)
            {
                drA0 = TRel(H, ObjFrame(drG.obj)); drHasA0 = true; drBackVis = false;      // his palm on it: it leaves his back
                AttachHand(me, drCopy, drA0); try { drCopy.Visible = true; } catch { } drCopyOn = true;
                Log("draw: took it at f" + F(f) + " - in his hand " + TS(drA0) + " (offline " + TS(DrawT[DGrab]) + ")");
            }
            if (drHasA0)
            {
                double[] Tg = GripFor(drG), Tt;
                if (f >= DSide) Tt = Tg;
                else
                {
                    double w = Ease((f - DGrab) / (DSide - DGrab));
                    Tt = TAdd(TabAt(DrawT, f), TLerp(TDiff(drA0, DrawT[DGrab]), TDiff(Tg, DrawT[DSide]), w));
                }
                AttachHand(me, drCopy, Tt);
            }
            if (f >= DN - 1.6) { drSt = 2; drAt = now; Play(me, DrawDict, drU, false); Log("draw: " + drU + " at f" + F(f)); }
        }
        else if (drSt == 2)
        {
            double ph = Phase(me, DrawDict, drU, drL ? (U2N - 1) / 30.0 : 0.767, GameClipSpeed, now);
            double[] Tt = GripFor(drG);
            if (DrawHide == 0 && hOk)
            {
                GTA.Object gw = GameWeapon(me, drG);
                if (gw != null)
                {
                    double[] Tl = TRel(H, ObjFrame(gw)); bool had = gripOf.ContainsKey(drG.model);
                    if (GripSample(drG.model, Tl)) { if (!had) Log("draw: the game's " + drG.mname + " in his hand " + TS(Tl) + " (was " + TS(Tt) + ")"); Tt = gripOf[drG.model]; }
                }
            }
            if (!drHasA0) { try { drCopy.Visible = true; } catch { } drCopyOn = true; drBackVis = false; drHasA0 = true; }
            if (drL && drOnR && now - drXAt < 0.15) Tt = TLerp(drX0, Tt, Ease((now - drXAt) / 0.15));      // Back2: from his left hand's hold
            AttachHand(me, drCopy, Tt);
            if (ph >= 0.97 || (now - drAt > 0.4 && !Playing(me, DrawDict, drU))) DrawEnd(me, true);
        }
        else if (drSt == 3)
        {
            AttachHand(me, drCopy, GripFor(drG));
            double ph = Phase(me, DrawDict, drK, drL ? (U2N - 1) / 30.0 : 0.7, drL ? DrawSpeed : GameClipSpeed, now);
            if (ph >= 0.95 || (now - drAt > 0.4 && !Playing(me, DrawDict, drK))) { drSt = 4; drAt = now; Play(me, DrawDict, drClip, false); Log("holster: " + DrawDict + "/" + drClip); }
        }
        else if (drSt == 4)
        {
            double f = Phase(me, DrawDict, drClip, (HN - 1) / 30.0, DrawSpeed, now) * (HN - 1);
            if (f < HGrab && drCopyOn)
            {
                double[] Tg = GripFor(drG), Tt = Tg;
                if (f > HSide && hOk)
                {
                    double[] B = TRel(H, ObjFrame(drG.obj));      // where it hangs, in his hand's frame now
                    Tt = TAdd(TabAt(HolT, f), TLerp(TDiff(Tg, HolT[HSide]), TDiff(B, TabAt(HolB, f)), Ease((f - HSide) / (HGrab - HSide))));
                }
                AttachHand(me, drCopy, Tt);
            }
            else if (drCopyOn) { CopyOff(); drBackVis = true; Log("holster: hung at f" + F(f)); }
            if (f >= HN - 1.2 || (now - drAt > 0.4 && !Playing(me, DrawDict, drClip))) DrawEnd(me, false);
        }
    }
    // (sl33, sl36) Back2: d2_ + u2_ played as one draw (f runs over both: d2_ 0..D2N-1, u2_ from there) - his left hand
    // takes it off his back by the receiver, round his left hip to the front of him, his right hand takes the grip (D2Hand),
    // both bring it up, his left hand rolling onto the forend
    void DrawStep1L(Ped me, double now, double[] H, bool hOk)
    {
        double[] HL = ObjFrame(drHandL);
        bool lOk = Math.Abs(HL[0] - me.Position.X) < 2 && Math.Abs(HL[1] - me.Position.Y) < 2 && Math.Abs(HL[2] - me.Position.Z) < 2.5;
        double f = drSt == 1 ? Phase(me, DrawDict, drClip, (D2N - 1) / 30.0, DrawSpeed, now) * (D2N - 1)
                             : D2N - 1 + Phase(me, DrawDict, drU, (U2N - 1) / 30.0, DrawSpeed, now) * (U2N - 1);
        if (drHasA0 && hOk && lOk) Diag2("draw", f, DSL2, DSR2, HL, H);
        if (drSt == 1 && f >= D2Grab && !drHasA0 && lOk)
        {
            drA0 = TRel(HL, ObjFrame(drG.obj)); drHasA0 = true; drBackVis = false;
            AttachHand(me, drCopy, drA0, 1219); try { drCopy.Visible = true; } catch { } drCopyOn = true;
            Log("draw: his left hand took it at f" + F(f) + " - " + TS(drA0) + " (offline " + TS(TComp(TComp(DrawT2[D2Grab], SX(drShift)), GripDelta(drG))) + ", held " + F(drShift) + " along it)");
        }
        if (drHasA0 && !drOnR)
        {
            double[] T = TComp(TabAt(DrawT2, f), SX(ShiftAt(f))), Tt = TComp(T, GripDelta(drG));
            // (sl43) the clip reaches for this gun where it hangs (its own grip): only the live difference is faded out
            if (f < D2Side) { double e = Ease((f - D2Grab) / (D2Side - D2Grab)); Tt = TAdd(Tt, TLerp(TDiff(drA0, TComp(TComp(DrawT2[D2Grab], SX(drShift)), GripDelta(drG))), TZero, e)); }
            AttachHand(me, drCopy, Tt, 1219);
        }
        if (f >= D2Hand && drHasA0 && !drOnR && hOk)
        {
            drOnR = true; drX0 = TRel(H, ObjFrame(drCopy)); drXAt = now;
            Log("draw: into his right hand at f" + F(f) + " - " + TS(drX0));
        }
        if (drOnR) AttachHand(me, drCopy, TLerp(drX0, GripFor(drG), Ease((now - drXAt) / 0.15)));
        if (drSt == 1 && f >= D2N - 1.6)
        {
            // u2_ first, then the weapon (sl36: u2_ started after the selection lost to the weapon's own unholster - the gun
            // swung out to his right hip); u2_ lasts as long as that unholster, both end together
            drSt = 2; drAt = now; Play(me, DrawDict, drU, true);      // (sl40) held on its last frame: OutStep lets it go
            drSel = true; drSelAt = now;
            try { Function.Call("SET_CURRENT_CHAR_WEAPON", me, drG.type, true); } catch { }
            WeaponVisible(me, false);
            if (!drHasA0) { drHasA0 = true; drOnR = true; drX0 = GripFor(drG); drXAt = now - 1; drBackVis = false; try { drCopy.Visible = true; } catch { } drCopyOn = true; }
            Log("draw: " + drU + " at f" + F(f) + ", " + WName(drG.type) + " selected (its own unholster ends with ours)");
        }
        else if (drSt == 2)
        {
            if (!drSelChk && now - drSelAt > 0.12) { drSelChk = true; Log("draw: after the selection " + drU + (Playing(me, DrawDict, drU) ? " plays" : " STOPPED") + ", weapon " + CurrentInHand(me)); }
            // (sl38) the weapon's own unholster never plays (the selection is forced) and the game switches his body to the
            // rifle idle only when u2_ ends (its last frame = that idle's first): while u2_ faded out (~0.2 s) his body blended
            // unarmed -> rifle idle under it and pulled his hands 7-10 cm off and back (sl37's swing; sl39: a slower
            // SET_CHAR_ANIM_BLEND_OUT_DELTA changed nothing). u2_ is held on its last frame till that switch is done (OutStep)
            if (DrawDiag) Log("u2 f" + F(f) + " ours " + AnimT(me, DrawDict, drU) + " idle " + AnimT(me, "move_rifle", "idle") + " weapon " + CurrentInHand(me));
            if (f >= D2N - 1 + (U2N - 1) * 0.999 || (now - drAt > 0.4 && !Playing(me, DrawDict, drU))) DrawEnd(me, true);
        }
    }
    // (sl33, sl36) Back2: k2_ + h2_ as one holster (the draw reversed): his right hand lowers it in front of him, his left
    // hand rolls onto the receiver, takes it (H2Hand), round his left hip onto the strap
    void HolsterStep4L(Ped me, double now)
    {
        double[] HL = ObjFrame(drHandL);
        bool lOk = Math.Abs(HL[0] - me.Position.X) < 2 && Math.Abs(HL[1] - me.Position.Y) < 2 && Math.Abs(HL[2] - me.Position.Z) < 2.5;
        double f = drSt == 3 ? Phase(me, DrawDict, drK, (K2N - 1) / 30.0, DrawSpeed, now) * (K2N - 1)
                             : K2N - 1 + Phase(me, DrawDict, drClip, (H2N - 1) / 30.0, DrawSpeed, now) * (H2N - 1);
        double[] H = ObjFrame(drHand);
        if (lOk && drCopyOn && f < H2Grab) Diag2("holster", f, HSL2, HSR2, HL, H);
        if (drSt == 3 && (f >= K2N - 1.6 || (now - drAt > 0.4 && !Playing(me, DrawDict, drK)))) { drSt = 4; drAt = now; Play(me, DrawDict, drClip, false); Log("holster: " + DrawDict + "/" + drClip + " at f" + F(f)); }
        if (!drOnL && f >= H2Hand && lOk && drCopyOn)
        {
            drOnL = true; drX0 = TRel(HL, ObjFrame(drCopy)); drXAt = now;
            Log("holster: into his left hand at f" + F(f) + " - " + TS(drX0) + " (offline " + TS(TComp(TComp(TabAt(HolT2, f), SX(ShiftAt(D2Side + H2Side - f))), GripDelta(drG))) + ")");
        }
        if (f < H2Grab && drCopyOn)
        {
            if (!drOnL) AttachHand(me, drCopy, GripFor(drG));
            else
            {
                double[] S = SX(ShiftAt(D2Side + H2Side - f)), T = TComp(TabAt(HolT2, f), S), Tt = TComp(T, GripDelta(drG));
                if (f > H2Side && lOk)
                {
                    double[] B = TRel(HL, ObjFrame(drG.obj));      // where it hangs, in his left hand's frame now
                    double e = Ease((f - H2Side) / (H2Grab - H2Side));
                    Tt = TAdd(Tt, TLerp(TZero, TDiff(B, TComp(TComp(TabAt(HolB2, f), S), GripDelta(drG))), e));      // (sl43) onto its own hang
                }
                if (now - drXAt < 0.15) Tt = TLerp(drX0, Tt, Ease((now - drXAt) / 0.15));
                AttachHand(me, drCopy, Tt, 1219);
            }
        }
        else if (drCopyOn) { CopyOff(); drBackVis = true; Log("holster: hung on his left shoulder at f" + F(f)); }
        if (drSt == 4 && (f >= K2N - 1 + H2N - 1.2 || (now - drAt > 0.4 && !Playing(me, DrawDict, drClip)))) DrawEnd(me, false);
    }
    void DrawEnd(Ped me, bool drawn)
    {
        if (drawn && drL) { drOutU = drU; drOutAt = lastNow; drOutHold = true; drOutIdle = -1; }
        if (drawn && drL && DrawDiag && tlAt == -2) { tlH = drHand; tlL = drHandL; tlS = drSpine; drHand = null; drHandL = null; drSpine = null; tlAt = -1; tlDict = drGame; tlU = drU; }
        CopyOff(); DelObj(drHand); drHand = null; DelObj(drHandL); drHandL = null; DelObj(drSpine); drSpine = null;
        if (DrawHide == 1 || drL) { try { if (drawn) { if (!(drL && drSel)) Function.Call("SET_CURRENT_CHAR_WEAPON", me, drG.type, true); } else if (drTo > 0) Function.Call("SET_CURRENT_CHAR_WEAPON", me, drTo, true); } catch { } }
        WeaponVisible(me, true);
        Log((drawn ? "draw: in his hands - " : "holster: done - ") + WName(drG.type));
        handType = drawn ? drG.type : -1; drBackVis = true; drSt = 0; drG = null;
    }
    void DrawAbort(Ped me, int cur, string why)
    {
        Log((drSt <= 2 ? "draw" : "holster") + ": stopped (" + why + ")");
        try { if (Playing(me, DrawDict, drClip) || Playing(me, DrawDict, drU) || Playing(me, DrawDict, drK)) Function.Call("CLEAR_CHAR_SECONDARY_TASK", me); } catch { }
        CopyOff(); DelObj(drHand); drHand = null; DelObj(drHandL); drHandL = null; DelObj(drSpine); drSpine = null;
        if ((DrawHide == 1 || drL) && cur == 0) { try { int w = drSt <= 2 ? drG.type : drTo; if (w > 0) Function.Call("SET_CURRENT_CHAR_WEAPON", me, w, true); cur = w; } catch { } }
        WeaponVisible(me, true);
        handType = cur; drBackVis = true; drSt = 0; drG = null;
    }
    void DrawReset()
    {
        CopyOff(); DelObj(drCopy); drCopy = null; DelObj(drHand); drHand = null; DelObj(gwProbe); gwProbe = null; DelObj(drHandL); drHandL = null; DelObj(drSpine); drSpine = null;
        drSt = 0; drG = null; drBackVis = true; handType = -99;
    }
    // (sl30) a grip reading counts once 4 frames in a row agree (1 cm, ~3 deg): the frame the game's object appears it is
    // not in his hand yet (sl30 stored one: the holster held the AK sideways)
    double[] gsLast; int gsN, gsModel;
    bool GripSample(int model, double[] T)
    {
        double n = Math.Sqrt(T[0] * T[0] + T[1] * T[1] + T[2] * T[2]);
        if (n < 0.05 || n > 0.7) { gsN = 0; gsLast = null; return false; }
        bool same = gsLast != null && gsModel == model && Math.Abs(T[0] - gsLast[0]) + Math.Abs(T[1] - gsLast[1]) + Math.Abs(T[2] - gsLast[2]) < 0.01
                    && Math.Abs(T[3] * gsLast[3] + T[4] * gsLast[4] + T[5] * gsLast[5] + T[6] * gsLast[6]) > 0.9996;
        gsN = same ? gsN + 1 : 0; gsLast = T; gsModel = model;
        if (gsN >= 3) { gripOf[model] = T; gripFresh[model] = true; if (gripFile != null) SaveGrips(); return true; }
        return false;
    }
    // (sl45) TLAD's street sweeper is never found by its model (sl42-44: "no w_e1_sweeper in his hand"), so its grip was
    // the AK's - and the AK's puts the sweeper's whole mesh (x +0.04..+0.52) 27 cm past his right palm: after the hand-over
    // it hung 25 cm below his hands. Fallback: the nearest object to his right hand that is not ours (probes / straps /
    // hung guns / the copy), within 0.45 m
    int gwNearLogged;
    GTA.Object GameWeaponNear(Ped me, Gun g)
    {
        try
        {
            double[] H = ObjFrame(gwProbe); GTA.Object best = null; double bd = 0.45;
            foreach (GTA.Object o in World.GetAllObjects())
            {
                if (o == null || !o.Exists() || o == drCopy || o == gwProbe) continue;
                int mh = 0; try { mh = o.Model.Hash; } catch { }
                if (mh == new Model(strapModel).Hash) continue;
                bool mine = false; foreach (Gun h in guns.Values) if (h.obj != null && h.obj == o) mine = true;
                if (mine) continue;
                Vector3 q = o.Position; double dx = q.X - H[0], dy = q.Y - H[1], dz = q.Z - H[2], d = Math.Sqrt(dx * dx + dy * dy + dz * dz);
                if (d < bd) { bd = d; best = o; }
            }
            if (best != null && gwNearLogged != g.model) { gwNearLogged = g.model; int bh = 0; try { bh = best.Model.Hash; } catch { } Log("grip: no " + g.mname + " by its model (0x" + g.model.ToString("X8") + "); nearest object to his hand 0x" + bh.ToString("X8") + " at " + F(bd) + " m - " + TS(TRel(H, ObjFrame(best)))); }
            return best;
        }
        catch (Exception ex) { Log("grip: near: " + ex.Message); return null; }
    }
    // the grip the game holds a back gun by, measured once per model while it is in his hands (for the holster)
    void GripWatch(Ped me, double now)
    {
        Gun g = handType > 0 ? GunOfType(handType) : null;
        if (g == null || g.at < 0 || gripFresh.ContainsKey(g.model) || gripTried.ContainsKey(g.model) || DrawHide != 0 || !StrapReady(now))
        {
            if (gwProbe != null) { DelObj(gwProbe); gwProbe = null; }
            return;
        }
        if (gwProbe == null || gwModel != g.model) { DelObj(gwProbe); gwProbe = NewProbe(me, 1232); gwModel = g.model; gwAt = now; return; }
        if (now - gwAt < 0.1) return;
        GTA.Object gw = GameWeapon(me, g);
        if (gw == null && now - gwAt > 0.5) gw = GameWeaponNear(me, g);      // (sl45)
        if (gw != null)
        {
            double[] H = ObjFrame(gwProbe);
            if (Math.Abs(H[0] - me.Position.X) < 2 && Math.Abs(H[2] - me.Position.Z) < 2.5 && GripSample(g.model, TRel(H, ObjFrame(gw)))) { Log("grip: the game's " + g.mname + " in his hand " + TS(gripOf[g.model])); DelObj(gwProbe); gwProbe = null; return; }
        }
        if (now - gwAt > 3) { gripTried[g.model] = true; Log("grip: no " + g.mname + " in his hand to measure"); DelObj(gwProbe); gwProbe = null; }
    }
    void Dump(Ped me)
    {
        try
        {
            double[] rp = VISlingMath.RotZ(me.Heading); Vector3 pp = me.Position;
            int cur = CurrentInHand(me);
            Log("dump: episode " + episode + ", in hand " + cur + ", hidden '" + hideWhy + "', back " + F(backSurf) + " (" + backWhy + "), order " + order + (sign > 0 ? "+" : "-") + (calDone ? " measured, err " + F(calErr) : " NOT measured") + ", offsets " + offMode + ", ped " + V(pp) + " heading " + F(me.Heading));
            try      // (r1203 chute) his components and the weapon in every slot
            {
                string cs = "dump: components";
                for (int c = 0; c < 10; c++) cs += " " + c + ":" + Function.Call<int>("GET_CHAR_DRAWABLE_VARIATION", me, c) + "/" + Function.Call<int>("GET_CHAR_TEXTURE_VARIATION", me, c);
                cs += " | slots";
                for (int sl = 0; sl < 11; sl++)      // (r1203) slots 0..10: 11 / 12 gave junk and an AccessViolation (sl11 dumps)
                {
                    GTA.Native.Pointer pt = typeof(int), pa = typeof(int), pm = typeof(int);
                    Function.Call("GET_CHAR_WEAPON_IN_SLOT", me, sl, pt, pa, pm);
                    int wt = (int)pt; if (wt != 0) cs += " " + sl + ":" + wt;
                }
                cs += " | has 41 " + Function.Call<bool>("HAS_CHAR_GOT_WEAPON", me, 41);
                Log(cs);
            }
            catch (Exception ex) { Log("dump: components " + ex.Message); }
            Log("dump: band skin " + (skOk ? "on" : "off") + " shoulders L " + V(skD[0]) + " R " + V(skD[1]) + " hips L " + V(skD[2]) + " R " + V(skD[3]) + " | sway out " + F(swO * 180 / Math.PI) + " side " + F(swS * 180 / Math.PI) + " deg, bob " + F(swB) + " m");      // (r1203 band)
            foreach (Gun gg in guns.Values) if (gg.spWant != null && gg.at >= 0 && gg.at <= 2) Log("dump: strap of " + WName(gg.type) + " on " + places[gg.at].name + " off by " + StrapErr(gg) + (StrapDetach ? "" : " (re-attached without detach)"));      // (r1203 band b)
            foreach (Gun g in guns.Values)
            {
                int gp = g.at >= 0 ? g.at : g.place; string s = "dump: " + WName(g.type) + " (" + g.mname + ") " + (gp >= 0 ? places[gp].name : "-") + (g.shown ? " shown" : " hidden");
                s += " | strap " + g.sp.Count + "/" + (g.spWant == null ? 0 : g.spWant.Count) + (g.spShown ? " shown" : " hidden");      // (r1203 straps)
                if (g.obj != null && g.obj.Exists() && gp >= 0)
                {
                    VISlingMath.Place p = PlaceFor(g, gp); if (g.stk > 0 && g.stLean != 0) { p = p.Copy(); p.lean = g.stLean; }      // (r1203 lean)
                    double[] q = ObjQ(g.obj), R = VISlingMath.Mul(VISlingMath.Tr(rp), TrueR(q));
                    double[] cm = { (g.mn[0] + g.mx[0]) / 2, (g.mn[1] + g.mx[1]) / 2, (g.mn[2] + g.mx[2]) / 2 };
                    double[] org = VISlingMath.MulV(VISlingMath.Tr(rp), D3(g.obj.Position - pp));
                    double[] ctr = VISlingMath.Add(org, VISlingMath.MulV(R, cm));
                    Vector3 bw = Vector3.Zero; try { bw = me.GetBonePosition((Bone)p.bone); } catch { }
                    double[] bl = VISlingMath.MulV(VISlingMath.Tr(rp), D3(bw - pp));
                    double[] bp; double[] br = BoneR(p.bone, out bp); double[] off, L, G, want; double surfNow = p.surf < 0 ? backSurf - g.rel : p.surf;
                    VISlingMath.Solve(p, bp, br, g.mn, g.mx, surfNow, g.stk, Gap, offMode, out off, out L, out G, out want);
                    s += " | world " + V(g.obj.Position) + " q " + V(new double[] { q[0], q[1], q[2] }) + " " + F(q[3]) + " | ped-local: centre " + V(ctr) + " (want " + V(want) + " in the bind pose), bone " + p.bone + " at " + V(bl) + " (bind " + V(bp) + "), centre - bone " + V(VISlingMath.Sub(ctr, bl)) + " (want " + V(VISlingMath.Sub(want, bp)) + "), barrel " + V(VISlingMath.Col(R, 0)) + " (want " + V(VISlingMath.Col(G, 0)) + "), side " + V(VISlingMath.Col(R, 1)) + " (want " + V(VISlingMath.Col(G, 1)) + ")";
                }
                Log(s);
            }
        }
        catch (Exception ex) { Log("dump: " + ex.Message); }
    }
}
