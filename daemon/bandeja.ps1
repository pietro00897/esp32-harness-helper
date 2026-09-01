# daemon/bandeja.ps1
# Icone na bandeja do sistema que sobe e supervisiona o daemon do help buddy
# sem janela nenhuma aparente. Chamado pelo instalador de inicializacao
# (iniciar-com-windows.js), atraves de um .vbs que engole ate o flash rapido
# de console que "powershell -WindowStyle Hidden" sozinho ainda deixa
# escapar. Para testar na mao:
#   powershell -NoProfile -ExecutionPolicy Bypass -File bandeja.ps1

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

$raiz = Split-Path -Parent $MyInvocation.MyCommand.Path
$logSaida = Join-Path $raiz 'daemon.out.log'
$logErro  = Join-Path $raiz 'daemon.err.log'
$node = (Get-Command node.exe).Source

function Iniciar-Daemon {
    # Se ja tem algo escutando na 8787 (outra copia rodando, ou um "npm
    # start" manual esquecido aberto), nao sobe outro por cima -- ele nunca
    # conseguiria ligar a porta e so gastaria memoria e CPU a toa.
    $ocupada = Test-NetConnection -ComputerName 127.0.0.1 -Port 8787 `
        -WarningAction SilentlyContinue -InformationLevel Quiet
    if ($ocupada) {
        $script:processo = $null
        return
    }
    $script:processo = Start-Process -FilePath $node -ArgumentList 'src/principal.js' `
        -WorkingDirectory $raiz -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput $logSaida -RedirectStandardError $logErro
}

Iniciar-Daemon

$icone = New-Object System.Windows.Forms.NotifyIcon
try { $icone.Icon = [System.Drawing.Icon]::ExtractAssociatedIcon($node) }
catch { $icone.Icon = [System.Drawing.SystemIcons]::Application }
$icone.Text = 'Help Buddy daemon'
$icone.Visible = $true

$menu = New-Object System.Windows.Forms.ContextMenuStrip

$itemPausar = New-Object System.Windows.Forms.ToolStripMenuItem 'Pausar coleta de uso'
$itemPausar.Add_Click({
    & $node (Join-Path $raiz 'pausar-uso.js') | Out-Null
    $icone.ShowBalloonTip(2000, 'Help Buddy', 'Coleta de uso pausada.',
        [System.Windows.Forms.ToolTipIcon]::Info)
})
$menu.Items.Add($itemPausar) | Out-Null

$itemRetomar = New-Object System.Windows.Forms.ToolStripMenuItem 'Retomar coleta de uso'
$itemRetomar.Add_Click({
    & $node (Join-Path $raiz 'retomar-uso.js') | Out-Null
    $icone.ShowBalloonTip(2000, 'Help Buddy', 'Coleta de uso retomada.',
        [System.Windows.Forms.ToolTipIcon]::Info)
})
$menu.Items.Add($itemRetomar) | Out-Null

$menu.Items.Add((New-Object System.Windows.Forms.ToolStripSeparator)) | Out-Null

$itemLog = New-Object System.Windows.Forms.ToolStripMenuItem 'Abrir log'
$itemLog.Add_Click({ Start-Process notepad.exe $logErro })
$menu.Items.Add($itemLog) | Out-Null

$itemSair = New-Object System.Windows.Forms.ToolStripMenuItem 'Sair (derruba o daemon)'
$itemSair.Add_Click({
    if ($script:processo -and -not $script:processo.HasExited) {
        Stop-Process -Id $script:processo.Id -Force -ErrorAction SilentlyContinue
    }
    $icone.Visible = $false
    [System.Windows.Forms.Application]::Exit()
})
$menu.Items.Add($itemSair) | Out-Null

$icone.ContextMenuStrip = $menu

# Vigia: se o daemon cair sozinho (crash), avisa e sobe de novo, em vez de
# deixar o icone na bandeja mentindo que esta tudo funcionando.
$vigia = New-Object System.Windows.Forms.Timer
$vigia.Interval = 30000
$vigia.Add_Tick({
    if ($script:processo -and $script:processo.HasExited) {
        $icone.ShowBalloonTip(3000, 'Help Buddy', 'O daemon caiu; subindo de novo.',
            [System.Windows.Forms.ToolTipIcon]::Warning)
        Iniciar-Daemon
    }
})
$vigia.Start()

[System.Windows.Forms.Application]::Run()
