// Tifa on the Quest 10: builds the low-poly parts of every thing, person and
// Tifa herself, the way the user's MegaVRMan game builds its guide
// (HallwayBlaster's GuideShapes and ToonKit): every face flat with its own
// colour painted on its corners (alpha: how much it glows), and each corner's
// place in its triangle in the second texture channel, so TifaToon.shader can
// ink every edge of every face with a dark line, cartoon style (the long edge
// across a four-cornered face is left out, so a box shows its six faces, not
// twelve triangles). The channel's fourth number marks a drawn face's eyes,
// brows and mouth (face = true), which her own camera does not see.
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Rendering;

public class TifaShapes
{
    readonly List<Vector3> vertices = new List<Vector3>(1024);
    readonly List<Vector3> normals = new List<Vector3>(1024);
    readonly List<Color32> colors = new List<Color32>(1024);
    readonly List<Vector4> edges = new List<Vector4>(1024);
    readonly List<int> triangles = new List<int>(2048);
    readonly bool linear;

    /// <summary>Added to every point given.</summary>
    public Vector3 offset = Vector3.zero;
    /// <summary>Inked edges (true) or not, for the shapes that follow.</summary>
    public bool ink = true;
    /// <summary>The shapes that follow are a drawn face's features (hidden from her own eyes).</summary>
    public bool face = false;

    public TifaShapes()
    {
        linear = QualitySettings.activeColorSpace == ColorSpace.Linear;
    }

    public bool IsEmpty => triangles.Count == 0;

    Color32 Paint(Color colour, float glow)
    {
        Color c = linear ? colour.linear : colour;
        return new Color32(
            (byte)Mathf.RoundToInt(Mathf.Clamp01(c.r) * 255f),
            (byte)Mathf.RoundToInt(Mathf.Clamp01(c.g) * 255f),
            (byte)Mathf.RoundToInt(Mathf.Clamp01(c.b) * 255f),
            (byte)Mathf.RoundToInt(Mathf.Clamp01(glow) * 255f));
    }

    // ------------------------------------------------------------------ faces

    /// <summary>A triangle facing toward outward; inkA, inkB, inkC: whether the edge opposite each corner is inked.</summary>
    public void Triangle(Vector3 a, Vector3 b, Vector3 c, Vector3 outward, Color colour, float glow = 0f,
        bool inkA = true, bool inkB = true, bool inkC = true)
    {
        a += offset; b += offset; c += offset;
        Vector3 n = Vector3.Cross(b - a, c - a);
        if (n.sqrMagnitude < 1e-14f) return;
        if (Vector3.Dot(n, outward) < 0f)
        {
            Vector3 swap = b; b = c; c = swap;
            bool flag = inkB; inkB = inkC; inkC = flag;
            n = -n;
        }
        n.Normalize();
        Color32 paint = Paint(colour, glow);
        bool inked = ink && glow < 0.5f;
        float x = inked && inkA ? 0f : 1f, y = inked && inkB ? 0f : 1f, z = inked && inkC ? 0f : 1f;
        float f = face ? 1f : 0f;
        int first = vertices.Count;
        vertices.Add(a); vertices.Add(b); vertices.Add(c);
        edges.Add(new Vector4(1f, y, z, f));
        edges.Add(new Vector4(x, 1f, z, f));
        edges.Add(new Vector4(x, y, 1f, f));
        for (int i = 0; i < 3; i++) { normals.Add(n); colors.Add(paint); }
        triangles.Add(first); triangles.Add(first + 1); triangles.Add(first + 2);
    }

    /// <summary>A four-cornered face (corners in order round it), facing toward outward, inked round its rim only.</summary>
    public void Quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 outward, Color colour, float glow = 0f)
    {
        Triangle(a, b, c, outward, colour, glow, true, false, true);
        Triangle(a, c, d, outward, colour, glow, true, true, false);
    }

    /// <summary>A flat panel round centre (right and up are half its width and height), facing along right x up.</summary>
    public void Panel(Vector3 centre, Vector3 right, Vector3 up, Color colour, float glow = 0f, bool bothSides = false)
    {
        Vector3 facing = Vector3.Cross(right, up);
        Vector3 a = centre - right - up, b = centre + right - up, c = centre + right + up, d = centre - right + up;
        Quad(a, b, c, d, facing, colour, glow);
        if (bothSides) Quad(a, b, c, d, -facing, colour, glow);
    }

    /// <summary>A flat convex face (a fan from its first corner), facing along facing, inked round its outline only.</summary>
    public void Face(Vector3[] corners, Vector3 facing, Color colour, float glow = 0f)
    {
        int n = corners.Length;
        for (int i = 1; i < n - 1; i++)
            Triangle(corners[0], corners[i], corners[i + 1], facing, colour, glow, true, i + 1 == n - 1, i == 1);
    }

    // ----------------------------------------------------------------- shapes

    /// <summary>A box of the given size round centre, turned by rotation.</summary>
    public void Box(Vector3 centre, Vector3 size, Quaternion rotation, Color colour, float glow = 0f)
    {
        Vector3 hx = rotation * new Vector3(size.x * 0.5f, 0f, 0f);
        Vector3 hy = rotation * new Vector3(0f, size.y * 0.5f, 0f);
        Vector3 hz = rotation * new Vector3(0f, 0f, size.z * 0.5f);
        BoxFace(centre, hx, hy, hz, colour, glow);
        BoxFace(centre, -hx, hy, -hz, colour, glow);
        BoxFace(centre, hz, hy, -hx, colour, glow);
        BoxFace(centre, -hz, hy, hx, colour, glow);
        BoxFace(centre, hy, hz, hx, colour, glow);
        BoxFace(centre, -hy, hz, -hx, colour, glow);
    }

    public void Box(Vector3 centre, Vector3 size, Color colour, float glow = 0f) => Box(centre, size, Quaternion.identity, colour, glow);

    void BoxFace(Vector3 centre, Vector3 normalHalf, Vector3 upHalf, Vector3 rightHalf, Color colour, float glow)
    {
        Vector3 c = centre + normalHalf;
        Quad(c - rightHalf - upHalf, c - rightHalf + upHalf, c + rightHalf + upHalf, c + rightHalf - upHalf, normalHalf, colour, glow);
    }

    /// <summary>A box with every edge and corner bevelled by bevel.</summary>
    public void Chamfer(Vector3 centre, Vector3 size, float bevel, Quaternion rotation, Color colour, float glow = 0f)
    {
        Vector3 o = size * 0.5f;
        bevel = Mathf.Clamp(bevel, 0f, Mathf.Min(o.x, Mathf.Min(o.y, o.z)) * 0.95f);
        if (bevel <= 0.0001f) { Box(centre, size, rotation, colour, glow); return; }
        Vector3 h = o - Vector3.one * bevel;
        Vector3 P(Vector3 v) => centre + rotation * v;
        for (int axis = 0; axis < 3; axis++)
            for (int sign = -1; sign <= 1; sign += 2)
            {
                Vector3 n = Vector3.zero; n[axis] = sign;
                int a1 = (axis + 1) % 3, a2 = (axis + 2) % 3;
                var c = new Vector3[4];
                float[] su = { -1f, 1f, 1f, -1f }, sv = { -1f, -1f, 1f, 1f };
                for (int k = 0; k < 4; k++)
                {
                    Vector3 v = Vector3.zero;
                    v[axis] = sign * o[axis]; v[a1] = su[k] * h[a1]; v[a2] = sv[k] * h[a2];
                    c[k] = P(v);
                }
                Quad(c[0], c[1], c[2], c[3], rotation * n, colour, glow);
            }
        for (int axis = 0; axis < 3; axis++)
        {
            int a1 = (axis + 1) % 3, a2 = (axis + 2) % 3;
            for (int s1 = -1; s1 <= 1; s1 += 2)
                for (int s2 = -1; s2 <= 1; s2 += 2)
                {
                    Vector3 p0 = Vector3.zero, p1 = Vector3.zero, p2 = Vector3.zero, p3 = Vector3.zero;
                    p0[axis] = -h[axis]; p0[a1] = s1 * o[a1]; p0[a2] = s2 * h[a2];
                    p1[axis] = h[axis]; p1[a1] = s1 * o[a1]; p1[a2] = s2 * h[a2];
                    p2[axis] = h[axis]; p2[a1] = s1 * h[a1]; p2[a2] = s2 * o[a2];
                    p3[axis] = -h[axis]; p3[a1] = s1 * h[a1]; p3[a2] = s2 * o[a2];
                    Vector3 n = Vector3.zero; n[a1] = s1; n[a2] = s2;
                    Quad(P(p0), P(p1), P(p2), P(p3), rotation * n, colour, glow);
                }
        }
        for (int sx = -1; sx <= 1; sx += 2)
            for (int sy = -1; sy <= 1; sy += 2)
                for (int sz = -1; sz <= 1; sz += 2)
                    Triangle(P(new Vector3(sx * o.x, sy * h.y, sz * h.z)), P(new Vector3(sx * h.x, sy * o.y, sz * h.z)),
                        P(new Vector3(sx * h.x, sy * h.y, sz * o.z)), rotation * new Vector3(sx, sy, sz), colour, glow);
    }

    public void Chamfer(Vector3 centre, Vector3 size, float bevel, Color colour, float glow = 0f) => Chamfer(centre, size, bevel, Quaternion.identity, colour, glow);

    /// <summary>
    /// A prism (a cone if topRadius is 0) standing on bottom along rotation's up: sides faces round,
    /// radius at the foot and topRadius at the top; spin turns the corners round (degrees); squash
    /// scales it across (x) and front to back (z).
    /// </summary>
    public void Prism(Vector3 bottom, Quaternion rotation, float radius, float topRadius, float height, int sides,
        Color colour, Color topColour, float glow = 0f, float spin = 0f, bool capTop = true, bool capBottom = true,
        Vector2 squash = default)
    {
        sides = Mathf.Max(3, sides);
        if (squash == default) squash = Vector2.one;
        Vector3 up = rotation * Vector3.up;
        Vector3 top = bottom + up * height;
        var low = new Vector3[sides];
        var high = new Vector3[sides];
        for (int i = 0; i < sides; i++)
        {
            float a = (spin + i * 360f / sides) * Mathf.Deg2Rad;
            Vector3 dir = rotation * new Vector3(Mathf.Cos(a) * squash.x, 0f, Mathf.Sin(a) * squash.y);
            low[i] = bottom + dir * radius;
            high[i] = top + dir * topRadius;
        }
        for (int i = 0; i < sides; i++)
        {
            int n = (i + 1) % sides;
            Vector3 middle = (low[i] + low[n] + high[i] + high[n]) * 0.25f;
            Vector3 outward = middle - (bottom + up * Vector3.Dot(middle - bottom, up));
            if (topRadius <= 0.0001f) Triangle(low[i], low[n], top, outward, colour, glow);
            else if (radius <= 0.0001f) Triangle(bottom, high[n], high[i], outward, colour, glow);
            else Quad(low[i], high[i], high[n], low[n], outward, colour, glow);
        }
        if (capTop && topRadius > 0.0001f) Fan(top, high, up, topColour, glow);
        if (capBottom && radius > 0.0001f) Fan(bottom, low, -up, colour, glow);
    }

    /// <summary>The same, upright, its top capped in topColour.</summary>
    public void Prism(Vector3 bottom, float radius, float topRadius, float height, int sides, Color colour, Color topColour,
        float glow = 0f, float spin = 0f, bool capTop = true, bool capBottom = true)
        => Prism(bottom, Quaternion.identity, radius, topRadius, height, sides, colour, topColour, glow, spin, capTop, capBottom);

    /// <summary>The same, upright and one colour.</summary>
    public void Prism(Vector3 bottom, float radius, float topRadius, float height, int sides, Color colour, float glow = 0f, float spin = 0f)
        => Prism(bottom, Quaternion.identity, radius, topRadius, height, sides, colour, colour, glow, spin);

    void Fan(Vector3 centre, Vector3[] rim, Vector3 facing, Color colour, float glow)
    {
        for (int i = 0; i < rim.Length; i++)
            Triangle(centre, rim[i], rim[(i + 1) % rim.Length], facing, colour, glow, true, false, false);
    }

    /// <summary>A round bar from a to b, radius at a and endRadius at b.</summary>
    public void Bar(Vector3 a, Vector3 b, float radius, float endRadius, int sides, Color colour, float glow = 0f, bool caps = true)
    {
        Vector3 along = b - a;
        float length = along.magnitude;
        if (length < 0.0001f) return;
        Quaternion rotation = Quaternion.FromToRotation(Vector3.up, along / length);
        Prism(a, rotation, radius, endRadius, length, sides, colour, colour, glow, 0f, caps, caps);
    }

    static readonly Vector3[] IcoPoints = MakeIcoPoints();
    static readonly int[] IcoFaces =
    {
        0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11,
        1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
        3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9,
        4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1
    };

    static Vector3[] MakeIcoPoints()
    {
        float t = (1f + Mathf.Sqrt(5f)) * 0.5f;
        Vector3[] p =
        {
            new Vector3(-1, t, 0), new Vector3(1, t, 0), new Vector3(-1, -t, 0), new Vector3(1, -t, 0),
            new Vector3(0, -1, t), new Vector3(0, 1, t), new Vector3(0, -1, -t), new Vector3(0, 1, -t),
            new Vector3(t, 0, -1), new Vector3(t, 0, 1), new Vector3(-t, 0, -1), new Vector3(-t, 0, 1)
        };
        for (int i = 0; i < p.Length; i++) p[i] = p[i].normalized;
        return p;
    }

    /// <summary>A ball of twenty faces (eighty if smooth): radii across, up and along; a band of bandColour round its middle if given.</summary>
    public void Ball(Vector3 centre, Vector3 radii, Color colour, float glow = 0f, bool smooth = false, Color? bandColour = null, float band = 0.18f)
    {
        for (int f = 0; f < IcoFaces.Length; f += 3)
        {
            Vector3 a = IcoPoints[IcoFaces[f]], b = IcoPoints[IcoFaces[f + 1]], c = IcoPoints[IcoFaces[f + 2]];
            if (!smooth) { BallFace(centre, radii, a, b, c, colour, glow, bandColour, band); continue; }
            Vector3 ab = (a + b).normalized, bc = (b + c).normalized, ca = (c + a).normalized;
            BallFace(centre, radii, a, ab, ca, colour, glow, bandColour, band);
            BallFace(centre, radii, ab, b, bc, colour, glow, bandColour, band);
            BallFace(centre, radii, ca, bc, c, colour, glow, bandColour, band);
            BallFace(centre, radii, ab, bc, ca, colour, glow, bandColour, band);
        }
    }

    void BallFace(Vector3 centre, Vector3 radii, Vector3 a, Vector3 b, Vector3 c, Color colour, float glow, Color? bandColour, float band)
    {
        Vector3 mid = (a + b + c) / 3f;
        Color use = bandColour.HasValue && Mathf.Abs(mid.y) < band ? bandColour.Value : colour;
        Triangle(centre + Scale(a, radii), centre + Scale(b, radii), centre + Scale(c, radii), Scale(mid, radii), use, glow);
    }

    static Vector3 Scale(Vector3 p, Vector3 radii) => new Vector3(p.x * radii.x, p.y * radii.y, p.z * radii.z);

    /// <summary>
    /// A ball of quads (sides round, rings from fromDegrees to toDegrees up its side: -90 the bottom,
    /// 90 the top), turned by rotation; capped below if capBottom; its rings alternate with bandColour.
    /// </summary>
    public void Orb(Vector3 centre, Vector3 radii, int sides, int rings, Color colour, float glow = 0f,
        float fromDegrees = -90f, float toDegrees = 90f, bool capBottom = false, Color? bandColour = null, Quaternion? rotation = null)
    {
        Quaternion rot = rotation ?? Quaternion.identity;
        sides = Mathf.Max(3, sides);
        rings = Mathf.Max(1, rings);
        Vector3 P(float phiDeg, float thetaDeg)
        {
            float phi = phiDeg * Mathf.Deg2Rad, theta = thetaDeg * Mathf.Deg2Rad;
            return centre + rot * new Vector3(Mathf.Cos(phi) * Mathf.Cos(theta) * radii.x, Mathf.Sin(phi) * radii.y, Mathf.Cos(phi) * Mathf.Sin(theta) * radii.z);
        }
        for (int j = 0; j < rings; j++)
        {
            float p0 = Mathf.Lerp(fromDegrees, toDegrees, j / (float)rings);
            float p1 = Mathf.Lerp(fromDegrees, toDegrees, (j + 1) / (float)rings);
            Color c = bandColour.HasValue && (j % 2 == 1) ? bandColour.Value : colour;
            for (int i = 0; i < sides; i++)
            {
                float t0 = i * 360f / sides, t1 = (i + 1) * 360f / sides;
                Vector3 a = P(p0, t0), b = P(p0, t1), cc = P(p1, t1), d = P(p1, t0);
                Vector3 outward = (a + b + cc + d) * 0.25f - centre;
                if (p0 <= -89.99f) Triangle(a, cc, d, outward, c, glow);
                else if (p1 >= 89.99f) Triangle(a, b, d, outward, c, glow);
                else Quad(a, b, cc, d, outward, c, glow);
            }
        }
        if (capBottom && fromDegrees > -89.99f)
        {
            var rim = new Vector3[sides];
            for (int i = 0; i < sides; i++) rim[i] = P(fromDegrees, i * 360f / sides);
            Vector3 capCentre = centre + rot * new Vector3(0f, Mathf.Sin(fromDegrees * Mathf.Deg2Rad) * radii.y, 0f);
            for (int i = 0; i < sides; i++)
                Triangle(capCentre, rim[i], rim[(i + 1) % sides], rot * Vector3.down, colour, glow, true, false, false);
        }
    }

    /// <summary>A box narrower (or wider) at the top: standing on bottomCentre, half its width and depth bottomHalf at the foot, topHalf at the top.</summary>
    public void Taper(Vector3 bottomCentre, Vector2 bottomHalf, Vector2 topHalf, float height, Quaternion rotation,
        Color colour, Color topColour, float glow = 0f, bool capBottom = true)
    {
        Vector3 up = rotation * Vector3.up * height;
        Vector3 rx = rotation * Vector3.right, rz = rotation * Vector3.forward;
        var low = new Vector3[4];
        var high = new Vector3[4];
        float[] sx = { -1f, 1f, 1f, -1f }, sz = { -1f, -1f, 1f, 1f };
        for (int k = 0; k < 4; k++)
        {
            low[k] = bottomCentre + rx * (sx[k] * bottomHalf.x) + rz * (sz[k] * bottomHalf.y);
            high[k] = bottomCentre + up + rx * (sx[k] * topHalf.x) + rz * (sz[k] * topHalf.y);
        }
        Vector3 middle = bottomCentre + up * 0.5f;
        for (int k = 0; k < 4; k++)
        {
            int n = (k + 1) % 4;
            Vector3 outward = (low[k] + low[n] + high[k] + high[n]) * 0.25f - middle;
            outward -= Vector3.Project(outward, up);
            Quad(low[k], low[n], high[n], high[k], outward, colour, glow);
        }
        Quad(high[0], high[1], high[2], high[3], up, topColour, glow);
        if (capBottom) Quad(low[0], low[3], low[2], low[1], -up, colour, glow);
    }

    /// <summary>A flat ring (a hoop seen from above): inner and outer radius, thickness, turned by rotation.</summary>
    public void Ring(Vector3 centre, Quaternion rotation, float inner, float outer, float thickness, int sides, Color colour, float glow = 0f)
    {
        Vector3 up = rotation * Vector3.up * (thickness * 0.5f);
        for (int i = 0; i < sides; i++)
        {
            float a0 = i * Mathf.PI * 2f / sides, a1 = (i + 1) * Mathf.PI * 2f / sides;
            Vector3 d0 = rotation * new Vector3(Mathf.Cos(a0), 0f, Mathf.Sin(a0));
            Vector3 d1 = rotation * new Vector3(Mathf.Cos(a1), 0f, Mathf.Sin(a1));
            Vector3 i0 = centre + d0 * inner, i1 = centre + d1 * inner, o0 = centre + d0 * outer, o1 = centre + d1 * outer;
            Quad(i0 + up, o0 + up, o1 + up, i1 + up, up, colour, glow);
            Quad(i0 - up, i1 - up, o1 - up, o0 - up, -up, colour, glow);
            Vector3 outMid = (d0 + d1) * 0.5f;
            Quad(o0 - up, o0 + up, o1 + up, o1 - up, outMid, colour, glow);
            Quad(i0 - up, i1 - up, i1 + up, i0 + up, -outMid, colour, glow);
        }
    }

    /// <summary>A disc lying in the plane across facing (a lens, a light, a burner), sides round, a hair proud of a face.</summary>
    public void Disc(Vector3 centre, Vector3 facing, float radius, int sides, Color colour, float glow = 0f, float thickness = 0.01f)
    {
        facing.Normalize();
        Prism(centre - facing * (thickness * 0.5f), Quaternion.FromToRotation(Vector3.up, facing), radius, radius * 0.94f, thickness, sides, colour, colour, glow, 0f, true, false);
    }

    // ------------------------------------------------------------------ result

    /// <summary>The mesh built so far, or null if there is nothing in it.</summary>
    public Mesh ToMesh(string meshName)
    {
        if (IsEmpty) return null;
        var mesh = new Mesh { name = meshName };
        if (vertices.Count > 65000) mesh.indexFormat = IndexFormat.UInt32;
        mesh.SetVertices(vertices);
        mesh.SetNormals(normals);
        mesh.SetColors(colors);
        mesh.SetUVs(1, edges);
        mesh.SetTriangles(triangles, 0, true);
        mesh.RecalculateBounds();
        mesh.UploadMeshData(true);
        return mesh;
    }

    public void Clear()
    {
        vertices.Clear(); normals.Clear(); colors.Clear(); edges.Clear(); triangles.Clear();
        offset = Vector3.zero; ink = true; face = false;
    }
}
