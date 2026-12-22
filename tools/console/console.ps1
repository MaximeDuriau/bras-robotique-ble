# Terminal de la console de la RA4E2, par le câble USB de débogage (SEGGER RTT).
#
# Lancer console.cmd (double-clic) : la bibliothèque J-Link d'e² studio est en 32 bits, il faut
# donc le PowerShell 32 bits. Rien à installer. Fonctionne pendant une session de débogage.
#
#   console.cmd                     terminal interactif, « quitter » ou Ctrl+C pour sortir
#   console.cmd -Commande "etat"    envoie une ligne, affiche la réponse et sort
#
# Le programme n'est jamais arrêté, ni la carte réinitialisée.
param(
    [string]$Commande = '',
    [string]$Dll = '',
    [string]$Composant = 'R7FA4E2B9',
    [int]$VitesseKHz = 4000
)

$ErrorActionPreference = 'Stop'

function Find-JLink {
    if ($Dll) { return (Get-Item -LiteralPath $Dll).FullName }
    $modeles = @(
        "$HOME\.eclipse\com.renesas.platform_*\DebugComp\RA\ARM\Segger_v*\JLinkARM.dll",
        "${env:ProgramFiles(x86)}\SEGGER\JLink*\JLinkARM.dll"
    )
    foreach ($modele in $modeles) {
        $trouvee = Get-Item -Path $modele -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
        if ($trouvee) { return $trouvee.FullName }
    }
    throw "JLinkARM.dll introuvable. Installe e² studio, ou donne son chemin avec -Dll."
}

if ([IntPtr]::Size -ne 4) { throw 'Il faut le PowerShell 32 bits : lance console.cmd.' }

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class Sonde
{
    const CallingConvention C = CallingConvention.Cdecl;

    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr LoadLibrary(string chemin);

    [DllImport("JLinkARM.dll", CallingConvention = C)] static extern IntPtr JLINKARM_OpenEx(IntPtr journal, IntPtr erreurs);
    [DllImport("JLinkARM.dll", CallingConvention = C)] static extern void JLINKARM_Close();
    [DllImport("JLinkARM.dll", CallingConvention = C, CharSet = CharSet.Ansi)]
    static extern int JLINKARM_ExecCommand(string commande, StringBuilder erreur, int taille);
    [DllImport("JLinkARM.dll", CallingConvention = C)] static extern int JLINKARM_TIF_Select(int lien);
    [DllImport("JLinkARM.dll", CallingConvention = C)] static extern void JLINKARM_SetSpeed(uint khz);
    [DllImport("JLinkARM.dll", CallingConvention = C)] static extern int JLINKARM_Connect();
    [DllImport("JLinkARM.dll", CallingConvention = C)] static extern sbyte JLINKARM_IsHalted();
    [DllImport("JLinkARM.dll", CallingConvention = C)] static extern int JLINK_RTTERMINAL_Control(uint action, uint[] reglage);
    [DllImport("JLinkARM.dll", CallingConvention = C)] static extern int JLINKARM_ReadMemEx(uint adresse, uint taille, byte[] donnees, uint options);
    [DllImport("JLinkARM.dll", CallingConvention = C)] static extern int JLINK_RTTERMINAL_Read(uint tampon, byte[] donnees, uint taille);
    [DllImport("JLinkARM.dll", CallingConvention = C)] static extern int JLINK_RTTERMINAL_Write(uint tampon, byte[] donnees, uint taille);

    static readonly Decoder decodeur = new UTF8Encoding(false).GetDecoder();

    static void Regler(string commande)
    {
        StringBuilder erreur = new StringBuilder(256);
        JLINKARM_ExecCommand(commande, erreur, erreur.Capacity);
        if (erreur.Length > 0) throw new Exception("J-Link : " + erreur);
    }

    public static void Ouvrir(string dll, string composant, int khz)
    {
        if (LoadLibrary(dll) == IntPtr.Zero) throw new Exception("Impossible de charger " + dll);
        Regler("DisableAutoUpdateFW"); /* jamais de mise à jour de la sonde depuis ce script */
        IntPtr erreur = JLINKARM_OpenEx(IntPtr.Zero, IntPtr.Zero);
        if (erreur != IntPtr.Zero) throw new Exception("Sonde introuvable : " + Marshal.PtrToStringAnsi(erreur));
        try
        {
            Regler("device = " + composant);
            JLINKARM_TIF_Select(1); /* SWD */
            JLINKARM_SetSpeed((uint)khz);
            if (JLINKARM_Connect() < 0) throw new Exception("La sonde répond, mais pas la carte.");
        }
        catch { JLINKARM_Close(); throw; }
    }

    /* La sonde seule ne cherche le bloc RTT qu'à partir de 0x20007000, et ce réglage n'est pas
       transmis quand e² studio partage la connexion. On cherche donc ici, dans toute la RAM. */
    const uint RAM = 0x20000000, TAILLE_RAM = 0xA000;
    static uint bloc; /* 0 : pas trouvé */

    static bool EstBloc(byte[] o, int i)
    {
        const string ID = "SEGGER RTT";
        for (int k = 0; k < 16; k++) if (o[i + k] != (k < ID.Length ? (byte)ID[k] : 0)) return false;
        return BitConverter.ToInt32(o, i + 16) == 1 && BitConverter.ToInt32(o, i + 20) == 1;
    }

    /* true si la console de la carte est là. À rappeler : le programme peut être rechargé. */
    public static bool Suivre()
    {
        byte[] o = new byte[24];
        if (bloc != 0 && JLINKARM_ReadMemEx(bloc, 24, o, 0) == 24 && EstBloc(o, 0)) return true;
        bloc = 0;
        o = new byte[TAILLE_RAM];
        for (uint n = 0; n < TAILLE_RAM; n += 4096)
        {
            byte[] page = new byte[4096];
            if (JLINKARM_ReadMemEx(RAM + n, 4096, page, 0) != 4096) return false;
            Array.Copy(page, 0, o, n, 4096);
        }
        for (int i = 0; i + 24 <= o.Length; i += 4)
        {
            if (!EstBloc(o, i)) continue;
            JLINK_RTTERMINAL_Control(1, null); /* oublie une recherche ou une adresse précédente */
            if (JLINK_RTTERMINAL_Control(0, new uint[] { RAM + (uint)i, 0, 0, 0 }) < 0) return false;
            bloc = RAM + (uint)i;
            return true;
        }
        return false;
    }

    public static bool EnPause() { return JLINKARM_IsHalted() == 1; }

    public static string Lire()
    {
        byte[] octets = new byte[2048];
        int n = JLINK_RTTERMINAL_Read(0, octets, (uint)octets.Length);
        if (n <= 0) return ""; /* négatif : bloc pas encore trouvé */
        char[] texte = new char[octets.Length];
        /* Un redémarrage remet la RAM à zéro : ces octets nuls ne sont pas du texte. */
        return new string(texte, 0, decodeur.GetChars(octets, 0, n, texte, 0)).Replace("\0", "");
    }

    /* Rend ce qui a été pris : 0 si la carte n'écoute pas. */
    public static int Ecrire(string ligne)
    {
        byte[] octets = Encoding.UTF8.GetBytes(ligne);
        return Math.Max(0, JLINK_RTTERMINAL_Write(0, octets, (uint)octets.Length));
    }

    public static void Fermer()
    {
        JLINK_RTTERMINAL_Control(1, null);
        JLINKARM_Close();
    }
}
'@

[Console]::OutputEncoding = New-Object System.Text.UTF8Encoding $false

function Send-Ligne([string]$ligne) {
    $octets = [Text.Encoding]::UTF8.GetByteCount($ligne) + 1
    if ([Sonde]::Ecrire($ligne + "`n") -ne $octets) {
        Write-Host "La carte n'écoute pas. Programme chargé et lancé (F8) ?" -ForegroundColor Yellow
    }
}

# Affiche ce qui arrive sans casser la ligne en train d'être tapée.
function Show-Recu([string]$recu, [string]$saisie) {
    if ($recu) {
        [Console]::Write("`r" + (' ' * ($saisie.Length + 2)) + "`r" + $recu.Replace("`n", "`r`n") + '> ' + $saisie)
    }
}

[Sonde]::Ouvrir((Find-JLink), $Composant, $VitesseKHz)
try {
    if ([Sonde]::EnPause()) {
        Write-Host "La carte est en pause. Débogueur ouvert : F8 dans e² studio. Débogueur fermé : ferme et relance ce terminal." -ForegroundColor Yellow
    }
    # Programme pas encore lancé : on lui laisse 3 s.
    $debut = [Diagnostics.Stopwatch]::StartNew()
    while (-not ($present = [Sonde]::Suivre()) -and $debut.ElapsedMilliseconds -lt 3000) {
        Start-Sleep -Milliseconds 100
    }

    if ($Commande) {
        Start-Sleep -Milliseconds 200
        while ([Sonde]::Lire()) { } # anciens messages
        Send-Ligne $Commande
        $debut.Restart()
        while ($debut.ElapsedMilliseconds -lt 500) {
            [Console]::Write([Sonde]::Lire())
            Start-Sleep -Milliseconds 50
        }
        return
    }

    Write-Host "Connecté. « aide » pour les commandes, « quitter » pour sortir." -ForegroundColor Green
    if (-not $present) {
        Write-Host "Console introuvable sur la carte. Programme à jour, chargé et lancé (F8) ?" -ForegroundColor Yellow
    }
    $saisie = ''
    [Console]::Write('> ')
    $debut.Restart()
    while ($true) {
        if ($debut.ElapsedMilliseconds -gt 1000) { # programme rechargé, ou enfin lancé ?
            $avant = $present
            $present = [Sonde]::Suivre()
            if ($present -and -not $avant) { Show-Recu "Console trouvée.`n" $saisie }
            $debut.Restart()
        }
        Show-Recu ([Sonde]::Lire()) $saisie
        while ([Console]::KeyAvailable) {
            $touche = [Console]::ReadKey($true)
            if ($touche.Key -eq 'Enter') {
                [Console]::WriteLine()
                if ($saisie.Trim() -eq 'quitter') { return }
                if ($saisie.Trim()) { Send-Ligne $saisie }
                $saisie = ''
                [Console]::Write('> ')
            } elseif ($touche.Key -eq 'Backspace') {
                if ($saisie.Length -gt 0) {
                    $saisie = $saisie.Substring(0, $saisie.Length - 1)
                    [Console]::Write("`b `b")
                }
            } elseif (-not [char]::IsControl($touche.KeyChar) -and $saisie.Length -lt 80) {
                $saisie += $touche.KeyChar
                [Console]::Write($touche.KeyChar)
            }
        }
        Start-Sleep -Milliseconds 20
    }
} finally {
    [Sonde]::Fermer()
}
