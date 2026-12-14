# Erzeugt alle Geraeusche des Spiels prozedural (eigene Arbeit, keine fremden Aufnahmen):
# Kanonendonner nah/fern, Drehbasse, Muskete, Kugelpfeifen, Einschlag in Holz, Wassereinschlag, Klingen,
# Wellen am Rumpf (Schleife), Wind in der Takelage (Schleife), Knarzen der Hoelzer, Schiffsglocke.
# Ausgabe: Content/Audio/Source/*.wav (16 bit, mono, 44,1 kHz). Import nach /Game/Audio mit Scripts/import_sounds.py.
# Aufruf: powershell -ExecutionPolicy Bypass -File Tools/gen_sounds.ps1
param([string]$Out = "$PSScriptRoot\..\Content\Audio\Source")
New-Item -ItemType Directory -Force $Out | Out-Null

$src = @'
using System;
using System.IO;
using System.Collections.Generic;

public static class SoundGen
{
    const int SR = 44100;
    static Random R;

    static double N() { return R.NextDouble() * 2.0 - 1.0; }

    // --- Filter ---
    class OnePoleLP { double a, y; public OnePoleLP(double hz) { Set(hz); } public void Set(double hz) { a = 1.0 - Math.Exp(-2.0 * Math.PI * hz / SR); } public double P(double x) { y += a * (x - y); return y; } }
    class OnePoleHP { OnePoleLP lp; public OnePoleHP(double hz) { lp = new OnePoleLP(hz); } public double P(double x) { return x - lp.P(x); } }
    class Biquad
    {
        double b0, b1, b2, a1, a2, x1, x2, y1, y2;
        public static Biquad BP(double hz, double q) { var f = new Biquad(); f.SetBP(hz, q); return f; }
        public static Biquad LP(double hz, double q) { var f = new Biquad(); f.SetLP(hz, q); return f; }
        public void SetBP(double hz, double q)
        {
            double w = 2 * Math.PI * Math.Min(hz, SR * 0.45) / SR, al = Math.Sin(w) / (2 * q), c = Math.Cos(w), a0 = 1 + al;
            b0 = al / a0; b1 = 0; b2 = -al / a0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
        }
        public void SetLP(double hz, double q)
        {
            double w = 2 * Math.PI * Math.Min(hz, SR * 0.45) / SR, al = Math.Sin(w) / (2 * q), c = Math.Cos(w), a0 = 1 + al;
            b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = (1 - c) / 2 / a0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
        }
        public double P(double x) { double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; }
    }

    // Einfacher Hall (Schroeder: 4 Kammfilter, 2 Allpaesse), fuer Weite ueber dem Wasser
    static double[] Reverb(double[] x, double decay, double wet, double damp)
    {
        int[] cl = { 1557, 1617, 1491, 1422 }; int[] al = { 225, 556 };
        double scale = decay;
        var outp = new double[x.Length];
        var cb = new double[4][]; var ci = new int[4]; var cf = new double[4];
        for (int k = 0; k < 4; k++) { cb[k] = new double[(int)(cl[k] * 2.2)]; }
        var ab = new double[2][]; var ai = new int[2];
        for (int k = 0; k < 2; k++) ab[k] = new double[al[k]];
        for (int n = 0; n < x.Length; n++)
        {
            double s = 0;
            for (int k = 0; k < 4; k++)
            {
                double y = cb[k][ci[k]];
                cf[k] = y * (1 - damp) + cf[k] * damp;
                cb[k][ci[k]] = x[n] * 0.25 + cf[k] * scale;
                ci[k] = (ci[k] + 1) % cb[k].Length;
                s += y;
            }
            for (int k = 0; k < 2; k++)
            {
                double b = ab[k][ai[k]];
                double y = -s * 0.5 + b;
                ab[k][ai[k]] = s + b * 0.5;
                ai[k] = (ai[k] + 1) % ab[k].Length;
                s = y;
            }
            outp[n] = x[n] * (1 - wet) + s * wet;
        }
        return outp;
    }

    static void Normalize(double[] x, double peak)
    {
        double m = 1e-9; foreach (var v in x) m = Math.Max(m, Math.Abs(v));
        for (int i = 0; i < x.Length; i++) x[i] *= peak / m;
    }
    static void Fade(double[] x, double inS, double outS)
    {
        int fi = (int)(inS * SR), fo = (int)(outS * SR);
        for (int i = 0; i < fi && i < x.Length; i++) x[i] *= (double)i / fi;
        for (int i = 0; i < fo && i < x.Length; i++) x[x.Length - 1 - i] *= (double)i / fo;
    }
    // Schleife ohne Naht: das Ende in den Anfang ueberblenden
    static double[] MakeLoop(double[] x, double xfadeS)
    {
        int xf = (int)(xfadeS * SR), n = x.Length - xf;
        var y = new double[n];
        for (int i = 0; i < n; i++) y[i] = x[i];
        for (int i = 0; i < xf; i++) { double t = (double)i / xf; y[i] = x[i] * Math.Sqrt(t) + x[n + i] * Math.Sqrt(1 - t); }
        return y;
    }
    static void Write(string path, double[] x)
    {
        using (var f = new BinaryWriter(File.Create(path)))
        {
            int bytes = x.Length * 2;
            f.Write(new char[] { 'R', 'I', 'F', 'F' }); f.Write(36 + bytes); f.Write(new char[] { 'W', 'A', 'V', 'E' });
            f.Write(new char[] { 'f', 'm', 't', ' ' }); f.Write(16); f.Write((short)1); f.Write((short)1); f.Write(SR); f.Write(SR * 2); f.Write((short)2); f.Write((short)16);
            f.Write(new char[] { 'd', 'a', 't', 'a' }); f.Write(bytes);
            foreach (var v in x) f.Write((short)Math.Round(Math.Max(-1, Math.Min(1, v)) * 32000));
        }
    }

    // --- Geraeusche ---
    static double[] Cannon(double secs, double size, bool far)
    {
        int n = (int)(secs * SR);
        var x = new double[n];
        var lpBody = new OnePoleLP(far ? 300 : 1400);
        var lpRumble = Biquad.LP(far ? 140 : 220, 0.7);
        var lpCrack = new OnePoleLP(far ? 900 : 6000);
        double ph = 0;
        for (int i = 0; i < n; i++)
        {
            double t = (double)i / SR;
            // Knall: sehr kurzer, breitbandiger Stoss
            double crack = N() * Math.Exp(-t / (far ? 0.03 : 0.012)) * (far ? 0.3 : 1.2);
            // Druckwelle: tiefer Ton, der absinkt
            double f = 30 + 55 * Math.Exp(-t / 0.15);
            ph += 2 * Math.PI * f / SR;
            double thump = Math.Sin(ph) * Math.Exp(-t / (0.35 * size)) * 1.4 * (t < 0.004 ? t / 0.004 : 1);
            // Grollen: gefiltertes Rauschen, das langsam ausklingt und dabei rollt
            double roll = 1 + 0.35 * Math.Sin(2 * Math.PI * 2.3 * t + 1.1) * Math.Sin(2 * Math.PI * 0.7 * t);
            double rumble = lpRumble.P(N()) * Math.Exp(-t / (far ? 1.4 : 0.9) / size) * 6.0 * roll * Math.Min(1, t / 0.01);
            double body = lpBody.P(N()) * Math.Exp(-t / 0.18) * 1.5;
            x[i] = lpCrack.P(crack) + thump + rumble + body;
        }
        // Echo von der Wasserflaeche und entfernten Kuesten, dann Hall
        if (far)
        {
            int d1 = (int)(0.21 * SR), d2 = (int)(0.63 * SR);
            for (int i = n - 1; i >= 0; i--) { if (i >= d1) x[i] += x[i - d1] * 0.35; if (i >= d2) x[i] += x[i - d2] * 0.2; }
        }
        x = Reverb(x, far ? 0.86 : 0.8, far ? 0.45 : 0.25, 0.45);
        Fade(x, 0, 0.4);
        Normalize(x, far ? 0.8 : 0.95);
        return x;
    }

    static double[] Musket(bool swivel)
    {
        int n = (int)((swivel ? 1.6 : 0.9) * SR);
        var x = new double[n];
        var lp = new OnePoleLP(swivel ? 2500 : 4500);
        var bp = Biquad.BP(swivel ? 180 : 420, 1.2);
        for (int i = 0; i < n; i++)
        {
            double t = (double)i / SR;
            double crack = N() * Math.Exp(-t / (swivel ? 0.012 : 0.006));
            double boom = bp.P(N()) * Math.Exp(-t / (swivel ? 0.25 : 0.09)) * (swivel ? 5 : 3);
            x[i] = lp.P(crack) * 1.4 + boom;
        }
        x = Reverb(x, 0.75, 0.22, 0.5);
        Fade(x, 0, 0.2);
        Normalize(x, 0.9);
        return x;
    }

    static double[] Whistle(double f0)
    {
        // Rundkugel fliegt vorbei: rauschendes Heulen, die Tonhoehe faellt (Doppler), laut im Vorbeiflug
        int n = (int)(1.3 * SR);
        var x = new double[n];
        var bp1 = Biquad.BP(f0, 9); var bp2 = Biquad.BP(f0 * 2.1, 6);
        var lp = new OnePoleLP(3000);
        for (int i = 0; i < n; i++)
        {
            double t = (double)i / SR, u = t / 1.3;
            double pass = 0.55;
            double f = f0 * (u < pass ? 1.25 - 0.1 * u : 0.75 + 0.2 * (1 - u));
            bp1.SetBP(f, 9); bp2.SetBP(f * 2.1, 6);
            double env = Math.Exp(-Math.Pow((u - pass) / 0.18, 2)) * 0.9 + 0.1 * Math.Exp(-Math.Pow((u - pass) / 0.45, 2));
            double s = N();
            x[i] = (bp1.P(s) * 1.0 + bp2.P(s) * 0.4 + lp.P(s) * 0.25) * env;
        }
        Fade(x, 0.05, 0.1);
        Normalize(x, 0.8);
        return x;
    }

    static double[] WoodHit(double size)
    {
        // Einschlag: Krachen, splitterndes Holz (viele kurze Knacker), dumpfe Resonanz des Rumpfes
        int n = (int)(1.6 * SR);
        var x = new double[n];
        var modes = new List<Biquad>(); var gains = new List<double>(); var decs = new List<double>();
        double[] mf = { 95, 160, 240, 370, 520, 780 };
        foreach (var f in mf) { modes.Add(Biquad.BP(f * (0.9 + 0.2 * R.NextDouble()) / size, 12)); gains.Add(1.0 / Math.Sqrt(f / 95)); decs.Add(0.12 + 0.25 * R.NextDouble()); }
        var lp = new OnePoleLP(5000);
        var crackl = new List<int>();
        int splinters = 40 + R.Next(40);
        for (int k = 0; k < splinters; k++) crackl.Add((int)(Math.Pow(R.NextDouble(), 2.2) * 0.9 * SR));
        var imp = new double[n];
        foreach (var c in crackl) { double a = 0.2 + R.NextDouble() * 0.8; for (int j = 0; j < 60 && c + j < n; j++) imp[c + j] += N() * a * Math.Exp(-j / 12.0); }
        for (int i = 0; i < n; i++)
        {
            double t = (double)i / SR;
            double hit = N() * Math.Exp(-t / 0.02) * 2.5;
            double e = hit + imp[i];
            double res = 0;
            for (int k = 0; k < modes.Count; k++) res += modes[k].P(e) * gains[k] * Math.Exp(-t / decs[k]);
            x[i] = res * 4 + lp.P(e) * 0.6;
        }
        x = Reverb(x, 0.7, 0.15, 0.5);
        Fade(x, 0, 0.3);
        Normalize(x, 0.9);
        return x;
    }

    static double[] Splash()
    {
        int n = (int)(1.8 * SR);
        var x = new double[n];
        var lp = new OnePoleLP(1800); var hp = new OnePoleHP(120);
        var bub = Biquad.BP(600, 8);
        for (int i = 0; i < n; i++)
        {
            double t = (double)i / SR;
            double plop = Math.Sin(2 * Math.PI * (90 + 200 * Math.Exp(-t / 0.05)) * t) * Math.Exp(-t / 0.08) * 0.8;
            double rush = hp.P(lp.P(N())) * (Math.Min(1, t / 0.02) * Math.Exp(-t / 0.35)) * 3.0;
            // fallendes Wasser der Saeule: Rauschen, das spaeter wieder ansteigt
            double fall = N() * 0.25 * Math.Exp(-Math.Pow((t - 0.9) / 0.35, 2));
            if (R.NextDouble() < 0.0015 * Math.Exp(-t / 0.6)) bub.SetBP(400 + R.NextDouble() * 900, 10);
            double bubble = bub.P(N()) * 0.6 * Math.Exp(-t / 0.5);
            x[i] = plop + rush + fall + bubble;
        }
        Fade(x, 0.002, 0.3);
        Normalize(x, 0.85);
        return x;
    }

    static double[] Clash()
    {
        // Entermesser auf Entermesser: kurzes, unharmonisches Klingen
        int n = (int)(0.7 * SR);
        var x = new double[n];
        double[] p = { 1.0, 2.76, 5.40, 8.93 };
        double f0 = 1600 + R.NextDouble() * 900;
        for (int i = 0; i < n; i++)
        {
            double t = (double)i / SR, s = 0;
            for (int k = 0; k < p.Length; k++) s += Math.Sin(2 * Math.PI * f0 * p[k] * t + k) * Math.Exp(-t / (0.18 / (k + 1))) / (k + 1);
            x[i] = s + N() * Math.Exp(-t / 0.004) * 0.8;
        }
        x = Reverb(x, 0.6, 0.15, 0.5);
        Normalize(x, 0.7);
        return x;
    }

    static double[] Waves(double secs)
    {
        // Wasser am Rumpf: Rauschen mit langsamen Wellenschlaegen, Gurgeln und Klatschen an der Bordwand
        int n = (int)((secs + 1.5) * SR);
        var x = new double[n];
        var lp1 = Biquad.LP(500, 0.7); var lp2 = new OnePoleLP(2500); var hp = new OnePoleHP(60);
        var slap = new double[n];
        for (double t0 = 0.3; t0 < secs + 1.5; t0 += 1.2 + R.NextDouble() * 1.8)
        {
            int c = (int)(t0 * SR); double a = 0.4 + R.NextDouble() * 0.6;
            var bp = Biquad.BP(180 + R.NextDouble() * 220, 2);
            for (int j = 0; j < SR * 0.6 && c + j < n; j++) slap[c + j] += bp.P(N()) * a * Math.Sin(Math.PI * Math.Min(1, j / (0.6 * SR))) * 2.0;
        }
        for (int i = 0; i < n; i++)
        {
            double t = (double)i / SR;
            double swell = 0.55 + 0.3 * Math.Sin(2 * Math.PI * t / 4.1) + 0.15 * Math.Sin(2 * Math.PI * t / 1.7 + 0.5);
            x[i] = hp.P(lp1.P(N()) * 2.2 * swell + lp2.P(N()) * 0.35 * swell * swell + slap[i]);
        }
        x = MakeLoop(x, 1.5);
        Normalize(x, 0.7);
        return x;
    }

    static double[] Wind(double secs)
    {
        // Wind in der Takelage: Rauschen und das Singen der Wanten und Stage (schwankende, leise Pfeiftoene)
        int n = (int)((secs + 2) * SR);
        var x = new double[n];
        var lp = Biquad.LP(800, 0.6); var hp = new OnePoleHP(150);
        var tones = new List<Biquad>(); var tf = new List<double>();
        foreach (var f in new double[] { 410, 523, 690, 880, 1170 }) { tones.Add(Biquad.BP(f, 40)); tf.Add(f); }
        for (int i = 0; i < n; i++)
        {
            double t = (double)i / SR;
            double gust = 0.6 + 0.25 * Math.Sin(2 * Math.PI * t / 7.3) + 0.15 * Math.Sin(2 * Math.PI * t / 2.9 + 1.3);
            double s = N();
            double air = hp.P(lp.P(s)) * 1.8 * gust;
            double sing = 0;
            for (int k = 0; k < tones.Count; k++)
            {
                double wob = 1 + 0.012 * Math.Sin(2 * Math.PI * (0.13 + 0.07 * k) * t + k);
                tones[k].SetBP(tf[k] * wob, 40);
                double env = Math.Max(0, Math.Sin(2 * Math.PI * t / (5.0 + 1.7 * k) + k * 1.9));
                sing += tones[k].P(s) * env * env * gust;
            }
            x[i] = air + sing * 2.2;
        }
        x = MakeLoop(x, 2);
        Normalize(x, 0.7);
        return x;
    }

    static double[] Creak(double secs, double pitch)
    {
        // Knarzen: Haft-Gleit-Reibung (Impulse mit sich aendernder Folge) durch die Resonanzen eines Balkens
        int n = (int)(secs * SR);
        var x = new double[n];
        var r1 = Biquad.BP(140 * pitch, 6); var r2 = Biquad.BP(310 * pitch, 8); var r3 = Biquad.BP(620 * pitch, 10);
        double next = 0;
        for (int i = 0; i < n; i++)
        {
            double t = (double)i / SR, u = t / secs;
            double env = Math.Sin(Math.PI * u);
            double rate = 25 + 60 * Math.Sin(Math.PI * Math.Pow(u, 0.7)) + 10 * Math.Sin(2 * Math.PI * 3 * t);
            double e = 0;
            if (t >= next) { e = 1.0 * (0.6 + 0.4 * R.NextDouble()); next = t + 1.0 / rate * (0.85 + 0.3 * R.NextDouble()); }
            e += N() * 0.02;
            x[i] = (r1.P(e) * 1.0 + r2.P(e) * 0.7 + r3.P(e) * 0.35) * env;
        }
        Fade(x, 0.02, 0.05);
        Normalize(x, 0.75);
        return x;
    }

    static double[] Bell()
    {
        // Schiffsglocke aus Bronze: Teiltoene einer Glocke (Unterton, Prim, Terz, Quint, Oktave ...), langer Nachklang
        int n = (int)(3.5 * SR);
        var x = new double[n];
        double f0 = 880;
        double[] p = { 0.5, 1.0, 1.183, 1.506, 2.0, 2.514, 2.662, 3.011, 4.166 };
        double[] a = { 0.5, 1.0, 0.6, 0.35, 0.5, 0.25, 0.18, 0.15, 0.1 };
        double[] d = { 2.6, 1.8, 1.2, 0.9, 0.8, 0.5, 0.45, 0.35, 0.25 };
        for (int i = 0; i < n; i++)
        {
            double t = (double)i / SR, s = 0;
            for (int k = 0; k < p.Length; k++) s += a[k] * Math.Sin(2 * Math.PI * f0 * p[k] * t * (1 + 0.0007 * Math.Sin(2 * Math.PI * 4 * t)) + k) * Math.Exp(-t / d[k]);
            s += N() * Math.Exp(-t / 0.003) * 0.6; // Anschlag des Kloeppels
            x[i] = s;
        }
        x = Reverb(x, 0.7, 0.12, 0.5);
        Fade(x, 0, 0.3);
        Normalize(x, 0.8);
        return x;
    }

    public static void Run(string dir)
    {
        R = new Random(1805);
        Write(Path.Combine(dir, "S_Cannon_Near_1.wav"), Cannon(4.0, 1.0, false));
        Write(Path.Combine(dir, "S_Cannon_Near_2.wav"), Cannon(4.0, 1.15, false));
        Write(Path.Combine(dir, "S_Cannon_Near_3.wav"), Cannon(4.0, 0.85, false));
        Write(Path.Combine(dir, "S_Cannon_Far_1.wav"), Cannon(6.0, 1.2, true));
        Write(Path.Combine(dir, "S_Cannon_Far_2.wav"), Cannon(6.0, 1.0, true));
        Write(Path.Combine(dir, "S_Swivel.wav"), Musket(true));
        Write(Path.Combine(dir, "S_Musket_1.wav"), Musket(false));
        Write(Path.Combine(dir, "S_Musket_2.wav"), Musket(false));
        Write(Path.Combine(dir, "S_Whistle_1.wav"), Whistle(520));
        Write(Path.Combine(dir, "S_Whistle_2.wav"), Whistle(380));
        Write(Path.Combine(dir, "S_WoodHit_1.wav"), WoodHit(1.0));
        Write(Path.Combine(dir, "S_WoodHit_2.wav"), WoodHit(1.3));
        Write(Path.Combine(dir, "S_WoodHit_3.wav"), WoodHit(0.8));
        Write(Path.Combine(dir, "S_Splash_1.wav"), Splash());
        Write(Path.Combine(dir, "S_Splash_2.wav"), Splash());
        Write(Path.Combine(dir, "S_Clash_1.wav"), Clash());
        Write(Path.Combine(dir, "S_Clash_2.wav"), Clash());
        Write(Path.Combine(dir, "S_Waves_Loop.wav"), Waves(12));
        Write(Path.Combine(dir, "S_Wind_Loop.wav"), Wind(14));
        Write(Path.Combine(dir, "S_Creak_1.wav"), Creak(1.4, 1.0));
        Write(Path.Combine(dir, "S_Creak_2.wav"), Creak(2.1, 0.8));
        Write(Path.Combine(dir, "S_Creak_3.wav"), Creak(1.0, 1.3));
        Write(Path.Combine(dir, "S_Bell.wav"), Bell());
    }
}
'@
Add-Type -TypeDefinition $src -Language CSharp
[SoundGen]::Run((Resolve-Path $Out).Path)
Get-ChildItem $Out -Filter *.wav | ForEach-Object { "{0,-24} {1,8:N0} KB" -f $_.Name, ($_.Length / 1KB) }
