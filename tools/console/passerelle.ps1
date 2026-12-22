# Affiche ce que la NUCLEO-WB09KE écrit sur son port série USB (115 200 bauds). Lecture seule.
# Lancer passerelle.cmd. Fermer la fenêtre ou Ctrl+C pour sortir.
param([int]$Secondes = 0) # 0 = sans fin

[Console]::OutputEncoding = [Text.Encoding]::UTF8
$fin = if ($Secondes -gt 0) { (Get-Date).AddSeconds($Secondes) } else { [DateTime]::MaxValue }

function Find-Port {
    $carte = Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match 'STLink.*\(COM\d+\)' } | Select-Object -First 1
    if ($carte -and ($carte.Name -match '\((COM\d+)\)')) { return $Matches[1] }
    return $null
}

$attente = $false
while ((Get-Date) -lt $fin) {
    $nom = Find-Port
    if (-not $nom) {
        if (-not $attente) { Write-Host 'Nucleo introuvable : branche son câble USB. J''attends...' -ForegroundColor Yellow }
        $attente = $true
        Start-Sleep -Seconds 1
        continue
    }
    $port = New-Object System.IO.Ports.SerialPort $nom, 115200, 'None', 8, 'One'
    $port.Encoding = [Text.Encoding]::UTF8
    $port.ReadTimeout = 500
    try {
        $port.Open()
        $attente = $false
        Write-Host "Connecté à la Nucleo sur $nom. Appuie sur B1, B2 ou B3." -ForegroundColor Green
        while (((Get-Date) -lt $fin) -and $port.IsOpen) {
            try { $ligne = $port.ReadLine().TrimEnd("`r") } catch [TimeoutException] { continue }
            # Les résultats des boutons ressortent parmi les lignes d'état.
            if ($ligne -like 'RA4E2 injoignable*') { Write-Host $ligne -ForegroundColor Red }
            elseif ($ligne -like 'RA4E2 *') { Write-Host $ligne }
            else { Write-Host $ligne -ForegroundColor Cyan }
        }
    }
    catch {
        if (-not $attente) { Write-Host "Port $nom perdu ou déjà utilisé par un autre programme. Je réessaie..." -ForegroundColor Yellow }
        $attente = $true
        Start-Sleep -Seconds 1
    }
    finally { $port.Dispose() }
}
