# Segeltuch-Textur (eigene Arbeit, prozedural): eine Tuchbahn breit (Kachel quer), Segelhoehe lang (oben = Kopfliek).
# Naehte an den Bahnkanten mit Stichreihe, Kopf- und Fussliek, drei Reffbaender mit Reffbaendseln, leichte Webstruktur,
# Verschmutzung zum Fuss hin. Ausgabe: Content/Textures/Sail/T_SailCloth.png
param([string]$Out = "$PSScriptRoot\..\Content\Textures\Sail\T_SailCloth.png")
Add-Type -AssemblyName System.Drawing
$W = 256; $H = 1024
$bytes = New-Object byte[] ($W * $H * 4)
$rnd = New-Object System.Random 1805
$noise = New-Object double[] ($W * $H)
for ($i = 0; $i -lt $noise.Length; $i++) { $noise[$i] = $rnd.NextDouble() }
$TwoPi = 2 * [Math]::PI
$reefs = @(0.11, 0.20, 0.29)
for ($y = 0; $y -lt $H; $y++) {
    $v = $y / $H
    for ($x = 0; $x -lt $W; $x++) {
        $c = 1.0
        # Webstruktur
        $c *= 0.975 + 0.05 * $noise[$y * $W + $x]
        if ((($x + $y) % 4) -eq 0) { $c *= 0.985 }
        # Bahnnaehte (doppelt gelegt), Stichreihe daneben
        $d = [Math]::Min($x, $W - 1 - $x)
        if ($d -lt 3) { $c *= 0.78 }
        elseif ($d -lt 16) { $c *= 1.02 }
        if ($d -eq 9 -and (([int]($y / 3)) % 2) -eq 0) { $c *= 0.86 }
        # Kopfliek (Tabling) mit Liektau, Fussliek
        if ($v -lt 0.006) { $c *= 0.55 } elseif ($v -lt 0.03) { $c *= 0.88 }
        if ($v -gt 0.988) { $c *= 0.62 } elseif ($v -gt 0.97) { $c *= 0.88 }
        # Reffbaender mit Reffbaendseln
        foreach ($r in $reefs) {
            $dy = ($v - $r) * $H
            if ([Math]::Abs($dy) -lt 7) { $c *= 0.9; if ([Math]::Abs($dy) -gt 5) { $c *= 0.85 } }
            foreach ($px in @(64, 192)) {
                $dx = $x - $px
                if (($dx * $dx + $dy * $dy) -lt 12) { $c *= 0.45 }
                elseif ([Math]::Abs($dx) -le 1 -and $dy -gt 0 -and $dy -lt 26) { $c *= 0.6 }
            }
        }
        # Verschmutzung: Flecken (quer kachelbar) und zum Fuss hin dunkler
        $u = $x / $W
        $blot = 0.5 + 0.25 * [Math]::Sin($TwoPi * $u + $v * 7.3) + 0.25 * [Math]::Sin($TwoPi * 2 * $u - $v * 13.1 + 1.7)
        $c *= 1.0 - 0.07 * $blot
        if ($v -gt 0.55) { $t = ($v - 0.55) / 0.45; $c *= 1.0 - 0.12 * $t * $t }
        $c = [Math]::Max(0.0, [Math]::Min(1.0, $c))
        $o = ($y * $W + $x) * 4
        $bytes[$o + 2] = [byte](255 * $c * 0.97)   # R
        $bytes[$o + 1] = [byte](255 * $c * 0.94)   # G
        $bytes[$o + 0] = [byte](255 * $c * 0.86)   # B
        $bytes[$o + 3] = 255
    }
}
$bmp = New-Object System.Drawing.Bitmap $W, $H, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$rect = New-Object System.Drawing.Rectangle 0, 0, $W, $H
$data = $bmp.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::WriteOnly, $bmp.PixelFormat)
[System.Runtime.InteropServices.Marshal]::Copy($bytes, 0, $data.Scan0, $bytes.Length)
$bmp.UnlockBits($data)
New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
"geschrieben: $Out"
