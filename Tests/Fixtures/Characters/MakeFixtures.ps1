# Genera los catalogos de prueba del Character System (5A.2): A y B, juegos con los mismos IDs y otro dibujo; Common, paquete compartido; A 1.0.1, regiones recolocadas.
# Halves (5B.2B, 04 seccion 17): piernas y torso en dos pistas unidas por la pelvis, con un orden de capas para tumbarse.
# Uso: pwsh -File MakeFixtures.ps1 -Out Tests/Fixtures/Characters [-Which Halves] (las paginas PNG dependen del zlib de .NET: se publican tal cual y su huella va en el manifiesto)
# -Which elige que catalogos se escriben: regenerar los ya publicados con otro .NET cambiaria los bytes de sus paginas.
param([Parameter(Mandatory)][string]$Out, [string[]]$Which = @('A', 'B', 'Common', 'Halves'))
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$utf8 = New-Object System.Text.UTF8Encoding($false)
$inv = [Globalization.CultureInfo]::InvariantCulture

# --- PNG RGBA de 8 bits, sin filtros, con zlib de .NET (los bytes dependen de esta version: se publican tal cual) ---
$crcTable = New-Object 'uint32[]' 256
for ($n = 0; $n -lt 256; $n++) {
  [uint32]$c = $n
  for ($k = 0; $k -lt 8; $k++) { if ($c -band 1) { $c = [uint32]([uint32]3988292384 -bxor ($c -shr 1)) } else { $c = [uint32]($c -shr 1) } }
  $crcTable[$n] = $c
}
function Crc32([byte[]]$Bytes) {
  [uint32]$c = [uint32]::MaxValue
  foreach ($b in $Bytes) { $c = [uint32]($crcTable[($c -bxor $b) -band 0xFF] -bxor ($c -shr 8)) }
  return [uint32]($c -bxor [uint32]::MaxValue)
}
function BigEndian([uint32]$Value) { $b = [BitConverter]::GetBytes($Value); [Array]::Reverse($b); return ,$b }
function Chunk([IO.Stream]$Stream, [string]$Type, [byte[]]$Data) {
  $typeBytes = [Text.Encoding]::ASCII.GetBytes($Type)
  $len = BigEndian ([uint32]$Data.Length); $Stream.Write($len, 0, 4)
  $body = New-Object byte[] (4 + $Data.Length); [Array]::Copy($typeBytes, 0, $body, 0, 4); [Array]::Copy($Data, 0, $body, 4, $Data.Length)
  $Stream.Write($body, 0, $body.Length)
  $crc = BigEndian (Crc32 $body); $Stream.Write($crc, 0, 4)
}
function New-Canvas([int]$Width, [int]$Height) { [pscustomobject]@{ Width = $Width; Height = $Height; Pixels = (New-Object byte[] ($Width * $Height * 4)) } }
function Fill($Canvas, [int]$X, [int]$Y, [int]$W, [int]$H, [int[]]$Rgba) {
  for ($j = $Y; $j -lt $Y + $H; $j++) { for ($i = $X; $i -lt $X + $W; $i++) {
    if ($i -lt 0 -or $j -lt 0 -or $i -ge $Canvas.Width -or $j -ge $Canvas.Height) { throw "fuera de la pagina: $i,$j" }
    $o = ($j * $Canvas.Width + $i) * 4
    for ($k = 0; $k -lt 4; $k++) { $Canvas.Pixels[$o + $k] = [byte]$Rgba[$k] }
  } }
}
function Save-Png($Canvas, [string]$Path) {
  New-Item -ItemType Directory -Force -Path (Split-Path $Path) | Out-Null
  $stride = $Canvas.Width * 4
  $raw = New-Object byte[] (($stride + 1) * $Canvas.Height)
  for ($y = 0; $y -lt $Canvas.Height; $y++) { [Array]::Copy($Canvas.Pixels, $y * $stride, $raw, $y * ($stride + 1) + 1, $stride) }
  $packed = New-Object IO.MemoryStream
  $z = New-Object IO.Compression.ZLibStream($packed, [IO.Compression.CompressionLevel]::Optimal, $true)
  $z.Write($raw, 0, $raw.Length); $z.Dispose()
  $png = New-Object IO.MemoryStream
  $png.Write([byte[]](0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A), 0, 8)
  $ihdr = New-Object IO.MemoryStream
  $ihdr.Write((BigEndian ([uint32]$Canvas.Width)), 0, 4); $ihdr.Write((BigEndian ([uint32]$Canvas.Height)), 0, 4)
  $ihdr.Write([byte[]](8, 6, 0, 0, 0), 0, 5) # 8 bits, RGBA, deflate, sin filtro adaptativo, sin entrelazado
  Chunk $png 'IHDR' $ihdr.ToArray()
  Chunk $png 'IDAT' $packed.ToArray()
  Chunk $png 'IEND' ([byte[]]@())
  [IO.File]::WriteAllBytes($Path, $png.ToArray())
  return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

# --- JSON legible: objetos con valores simples en una linea; el resto, con sangria de dos espacios ---
function IsScalar($v) { return ($null -eq $v) -or ($v -is [string]) -or ($v -is [bool]) -or ($v -is [int]) -or ($v -is [long]) -or ($v -is [double]) }
function IsScalarList($v) {
  if ($v -is [string] -or $v -is [Collections.IDictionary] -or -not ($v -is [Collections.IEnumerable])) { return $false }
  foreach ($i in $v) { if (-not (IsScalar $i)) { return $false } }
  return $true
}
# En una linea: un valor simple, una lista de valores simples o un objeto cuyos valores son de esas dos clases.
function IsFlat($v) {
  if ((IsScalar $v) -or (IsScalarList $v)) { return $true }
  if ($v -is [Collections.IDictionary]) { foreach ($k in $v.Keys) { if (-not ((IsScalar $v[$k]) -or (IsScalarList $v[$k]))) { return $false } }; return $true }
  return $false
}
function ToJson($Value, [int]$Indent = 0) {
  $pad = '  ' * $Indent
  if ($null -eq $Value) { return 'null' }
  if ($Value -is [bool]) { return $(if ($Value) { 'true' } else { 'false' }) }
  if ($Value -is [int] -or $Value -is [long]) { return $Value.ToString($inv) }
  if ($Value -is [double]) { return $Value.ToString('R', $inv) }
  if ($Value -is [string]) { return '"' + $Value.Replace('\', '\\').Replace('"', '\"') + '"' }
  if ($Value -is [Collections.IDictionary]) {
    if ($Value.Count -eq 0) { return '{}' }
    if ((IsFlat $Value) -and $Indent -gt 0) { return '{' + (($Value.Keys | ForEach-Object { (ToJson ([string]$_)) + ': ' + (ToJson $Value[$_] 0) }) -join ', ') + '}' }
    $items = foreach ($k in $Value.Keys) { "$pad  " + (ToJson ([string]$k)) + ': ' + (ToJson $Value[$k] ($Indent + 1)) }
    return "{`n" + ($items -join ",`n") + "`n$pad}"
  }
  if ($Value -is [Collections.IEnumerable]) {
    $list = New-Object System.Collections.ArrayList; foreach ($i in $Value) { [void]$list.Add($i) } # sin @(): con List[object] falla y desenrolla listas anidadas
    if ($list.Count -eq 0) { return '[]' }
    if (IsFlat $Value) { return '[' + (($list | ForEach-Object { ToJson $_ 0 }) -join ', ') + ']' }
    $items = foreach ($i in $list) { "$pad  " + (ToJson $i ($Indent + 1)) }
    return "[`n" + ($items -join ",`n") + "`n$pad]"
  }
  throw "tipo no admitido: $($Value.GetType())"
}
function Save-Json($Value, [string]$Path) {
  New-Item -ItemType Directory -Force -Path (Split-Path $Path) | Out-Null
  [IO.File]::WriteAllText($Path, (ToJson $Value) + "`n", $utf8)
}
function List { $l = New-Object 'System.Collections.Generic.List[object]'; foreach ($a in $args) { $l.Add($a) }; return ,$l }
function Repeat($Value, [int]$Count) { $l = New-Object 'System.Collections.Generic.List[object]'; for ($i = 0; $i -lt $Count; $i++) { $l.Add($Value) }; return ,$l }

# --- Datos comunes de los rigs: lienzo 48x64 con los pies en (24,58), como el ejemplo de 04 seccion 4 ---
$clips = [ordered]@{
  idle   = [ordered]@{ clipId = 'idle'; frames = 2; fps = 2; mode = 'loop'; mirror = $true; entryMarks = (List); marks = (List) }
  walk   = [ordered]@{ clipId = 'walk'; frames = 8; fps = 8; mode = 'loop'; mirror = $true; entryMarks = (List)
                       marks = (List ([ordered]@{ frame = 2; markId = 'step' }) ([ordered]@{ frame = 6; markId = 'step' })) }
  attack = [ordered]@{ clipId = 'attack'; frames = 4; fps = 8; mode = 'once'; mirror = $true; entryMarks = (List 'swing')
                       marks = (List ([ordered]@{ frame = 2; markId = 'hit' })) }
  death  = [ordered]@{ clipId = 'death'; frames = 3; fps = 6; mode = 'once'; mirror = $true; entryMarks = (List); marks = (List ([ordered]@{ frame = 2; markId = 'fall' })) }
}
# Sockets por vista; la mano derecha mira a la camara en S y a la derecha en E. En E, cuadro 2 de walk: (31,37) (04 seccion 4).
$baseSockets = @{
  S  = @{ body = @(24, 40); head = @(24, 22); 'hand.right' = @(17, 40); 'hand.left' = @(31, 40) }
  SE = @{ body = @(24, 40); head = @(25, 22); 'hand.right' = @(22, 39); 'hand.left' = @(32, 39) }
  E  = @{ body = @(24, 40); head = @(26, 22); 'hand.right' = @(31, 37); 'hand.left' = @(20, 38) }
  NE = @{ body = @(24, 40); head = @(25, 22); 'hand.right' = @(31, 40); 'hand.left' = @(19, 39) }
  N  = @{ body = @(24, 40); head = @(24, 22); 'hand.right' = @(31, 40); 'hand.left' = @(17, 40) }
}
function Poses([string[]]$Views, [string[]]$Actions) {
  $poses = [ordered]@{}
  foreach ($action in $Actions) {
    $byView = [ordered]@{}
    foreach ($view in $Views) {
      $frames = New-Object 'System.Collections.Generic.List[object]'
      for ($f = 0; $f -lt $clips[$action].frames; $f++) {
        $bob = if ($action -eq 'walk') { $f % 2 } elseif ($action -eq 'death') { $f * 4 } else { 0 } # el cuerpo baja al caer
        $frame = [ordered]@{}
        foreach ($socket in 'body', 'head', 'hand.right', 'hand.left') {
          $p = $baseSockets[$view][$socket]
          $frame[$socket] = (List $p[0] ($p[1] + $bob))
        }
        $frames.Add($frame)
      }
      $byView[$view] = $frames
    }
    $poses[$action] = $byView
  }
  return $poses
}
$sockets = List ([ordered]@{ socketId = 'body' }) ([ordered]@{ socketId = 'head'; parent = 'body' }) ([ordered]@{ socketId = 'hand.right'; parent = 'body' }) ([ordered]@{ socketId = 'hand.left'; parent = 'body' })
$layers = List 'torso' 'face' 'hair' 'head.top' 'tool.right'
$rigSmall = [ordered]@{
  rigId = 'small.v1'; revision = 1; projection = 'topdown'; scale = 1; canvas = (List 48 64); root = (List 24 58); directions = 4; hysteresis = 10
  sockets = $sockets; layers = $layers
  order = [ordered]@{
    S = (List 'torso' 'face' 'hair' 'head.top' 'tool.right'); E = (List 'torso' 'face' 'hair' 'head.top' 'tool.right')
    N = (List 'tool.right' 'torso' 'hair' 'head.top'); W = (List 'tool.right' 'torso' 'face' 'hair' 'head.top')
  }
  actions = [ordered]@{ idle = 'idle'; walk = 'walk'; attack = 'attack'; death = 'death' }
  poses = (Poses @('S', 'E', 'N') @('idle', 'walk', 'attack', 'death'))
  fallbacks = (List ([ordered]@{ view = 'W'; from = 'E'; operation = 'mirror' }))
}
$rigSmall8 = [ordered]@{
  rigId = 'small8.v1'; revision = 1; projection = 'topdown'; scale = 1; canvas = (List 48 64); root = (List 24 58); directions = 8; hysteresis = 5
  sockets = $sockets; layers = $layers
  order = [ordered]@{
    S = (List 'torso' 'face' 'hair' 'head.top'); SE = (List 'torso' 'face' 'hair' 'head.top'); E = (List 'torso' 'face' 'hair' 'head.top')
    NE = (List 'torso' 'hair' 'head.top'); N = (List 'torso' 'hair' 'head.top')
  }
  actions = [ordered]@{ idle = 'idle'; walk = 'walk' }
  poses = (Poses @('S', 'SE', 'E', 'NE', 'N') @('idle', 'walk'))
  fallbacks = (List ([ordered]@{ view = 'SW'; from = 'SE'; operation = 'mirror' }) ([ordered]@{ view = 'W'; from = 'E'; operation = 'mirror' }) ([ordered]@{ view = 'NW'; from = 'NE'; operation = 'mirror' }))
}

# Una pose de pieza: la misma region en cada cuadro de la accion.
function PartPoses([hashtable]$RegionByView, [string[]]$Actions) {
  $poses = [ordered]@{}
  foreach ($action in $Actions) {
    $byView = [ordered]@{}
    foreach ($view in @('S', 'SE', 'E', 'NE', 'N', 'W')) {
      if ($RegionByView.ContainsKey($view)) { $byView[$view] = (Repeat $RegionByView[$view] $clips[$action].frames) }
    }
    $poses[$action] = $byView
  }
  return $poses
}
function Part([string]$Id, [string]$Slot, [string[]]$Channels, [bool]$Editable, [bool]$Mirror, [string[]]$Hides, $Regions, $Fragments) {
  $channelList = New-Object 'System.Collections.Generic.List[object]'; foreach ($c in $Channels) { $channelList.Add($c) }
  $part = [ordered]@{ partId = $Id; slot = $Slot; families = (List 'human.small'); variants = (List 'standard'); channels = $channelList; visibilityEditable = $Editable }
  $hidesList = New-Object 'System.Collections.Generic.List[object]'; foreach ($h in $Hides) { $hidesList.Add($h) }
  $part.representations = [ordered]@{ '2d' = [ordered]@{ mirror = $Mirror; hides = $hidesList; regions = $Regions; fragments = $Fragments } }
  return $part
}
function Region([string]$Page, [int[]]$Rect, [int[]]$Pivot) { [ordered]@{ page = $Page; rect = (List $Rect[0] $Rect[1] $Rect[2] $Rect[3]); pivot = (List $Pivot[0] $Pivot[1]) } }

# --- Arte: rectangulos con borde; una marca de 2x2 senala el frente para distinguir un espejo de un dibujo propio ---
function Box($Canvas, [int[]]$Rect, [int[]]$Fill, [int[]]$Edge, [int[]]$Mark, [string]$MarkSide) {
  Fill $Canvas $Rect[0] $Rect[1] $Rect[2] $Rect[3] $Edge
  Fill $Canvas ($Rect[0] + 1) ($Rect[1] + 1) ($Rect[2] - 2) ($Rect[3] - 2) $Fill
  if ($MarkSide) {
    $mx = switch ($MarkSide) { 'left' { $Rect[0] + 1 } 'right' { $Rect[0] + $Rect[2] - 3 } default { $Rect[0] + [int]($Rect[2] / 2) - 1 } }
    Fill $Canvas $mx ($Rect[1] + 2) 2 2 $Mark
  }
}

function Build-Game([string]$Root, [string]$Owner, [string]$CatalogId, [string]$Version, [bool]$Relocated, [string]$Style, [bool]$WithScout, [bool]$WithMigration) {
  $content = Join-Path $Out $Root
  $meta = Join-Path $content "Characters\$Owner\$Version"
  $tex = "$Owner/$Version"
  # Tonos neutros (se tintan por multiplicacion) distintos en A y B: los pixeles de la pieza homonima se distinguen.
  if ($Style -eq 'A') { $cloth = @(220, 220, 220, 255); $clothEdge = @(90, 90, 90, 255); $hairFill = @(200, 200, 200, 255) }
  else { $cloth = @(150, 150, 150, 255); $clothEdge = @(40, 40, 40, 255); $hairFill = @(120, 120, 120, 255) }
  $mark = @(255, 255, 255, 255)
  # Distribucion de regiones: 1.0.0 en filas; 1.0.1 las mismas regiones en otro orden y en paginas mas altas.
  $t = @{ S = @(0, 0, 16, 24); SE = @(16, 0, 16, 24); E = @(32, 0, 16, 24); NE = @(48, 0, 16, 24); N = @(64, 0, 16, 24) }
  $h = @{ S = @(0, 24, 12, 8); SE = @(12, 24, 12, 8); E = @(24, 24, 12, 8); NE = @(36, 24, 12, 8); N = @(48, 24, 12, 8) }
  $fc = @{ S = @(0, 32, 8, 6); SE = @(8, 32, 8, 6); E = @(16, 32, 8, 6) }
  $l = @{ S = @(0, 0, 12, 16); N = @(16, 0, 12, 16); W = @(32, 0, 12, 16); E = @(64, 32, 12, 16) } # E: la region de 04 seccion 4
  $bodySize = @(128, 64); $propsSize = @(128, 64)
  if ($Relocated) {
    $t = @{ N = @(0, 0, 16, 24); NE = @(0, 24, 16, 24); E = @(0, 48, 16, 24); SE = @(0, 72, 16, 24); S = @(0, 96, 16, 24) }
    $h = @{ N = @(20, 0, 12, 8); NE = @(20, 10, 12, 8); E = @(20, 20, 12, 8); SE = @(20, 30, 12, 8); S = @(20, 40, 12, 8) }
    $fc = @{ E = @(36, 0, 8, 6); SE = @(36, 8, 8, 6); S = @(36, 16, 8, 6) }
    $l = @{ W = @(0, 0, 12, 16); E = @(16, 0, 12, 16); N = @(32, 0, 12, 16); S = @(48, 0, 12, 16) }
    $bodySize = @(48, 128); $propsSize = @(64, 16)
  }
  $body = New-Canvas $bodySize[0] $bodySize[1]
  $props = New-Canvas $propsSize[0] $propsSize[1]
  $side = @{ S = 'center'; SE = 'right'; E = 'right'; NE = 'right'; N = $null; W = 'left' }
  foreach ($v in $t.Keys) { Box $body $t[$v] $cloth $clothEdge $mark $side[$v]; if ($Style -eq 'B') { Fill $body ($t[$v][0] + 7) ($t[$v][1] + 1) 2 22 $clothEdge } }
  foreach ($v in $h.Keys) { Box $body $h[$v] $hairFill $clothEdge $mark $side[$v] }
  foreach ($v in $fc.Keys) { Box $body $fc[$v] @(230, 180, 150, 255) @(120, 70, 50, 255) @(20, 20, 20, 255) $side[$v] }
  foreach ($v in $l.Keys) { Box $props $l[$v] @(250, 200, 40, 255) @(120, 80, 0, 255) @(255, 255, 255, 255) $side[$v] }
  $bodyHash = Save-Png $body (Join-Path $content "Textures\$Owner\$Version\body.png")
  $propsHash = Save-Png $props (Join-Path $content "Textures\$Owner\$Version\props.png")

  $regions = [ordered]@{}; $byView = @{}
  foreach ($v in 'S', 'SE', 'E', 'NE', 'N') { $regions["torso.$($v.ToLowerInvariant())"] = Region 'body' $t[$v] @(8, 18); $byView[$v] = "torso.$($v.ToLowerInvariant())" }
  $linen = Part 'linen01' 'torso' @('cloth') $true $true @() $regions (List ([ordered]@{ fragmentId = 'body'; layer = 'torso'; socket = 'body'; channel = 'cloth'
    poses = (PartPoses $byView @('idle', 'walk', 'attack', 'death')) }))
  $regions = [ordered]@{}; $byView = @{}
  # El pelo tiene el pivote descentrado (5 de 12): al reflejarlo, el pivote pasa a 7 y la prueba lo nota.
  foreach ($v in 'S', 'SE', 'E', 'NE', 'N') { $regions["hair.$($v.ToLowerInvariant())"] = Region 'body' $h[$v] @(5, 6); $byView[$v] = "hair.$($v.ToLowerInvariant())" }
  $short = Part 'short02' 'hair' @('hair') $true $true @() $regions (List ([ordered]@{ fragmentId = 'hair'; layer = 'hair'; socket = 'head'; channel = 'hair'
    poses = (PartPoses $byView @('idle', 'walk', 'attack', 'death')) }))
  $regions = [ordered]@{}; $byView = @{}
  foreach ($v in 'S', 'SE', 'E') { $regions["face.$($v.ToLowerInvariant())"] = Region 'body' $fc[$v] @(4, 1); $byView[$v] = "face.$($v.ToLowerInvariant())" }
  $face = Part 'face01' 'face' @() $false $true @() $regions (List ([ordered]@{ fragmentId = 'face'; layer = 'face'; socket = 'head'
    poses = (PartPoses $byView @('idle', 'walk', 'attack', 'death')) }))
  # La linterna es unilateral: sin espejo, con su propio dibujo para W (04 seccion 4, ausencias y simetria).
  $regions = [ordered]@{}; $byView = @{}
  foreach ($v in 'S', 'N', 'W', 'E') { $regions["lantern.$($v.ToLowerInvariant())"] = Region 'props' $l[$v] @(3, 2); $byView[$v] = "lantern.$($v.ToLowerInvariant())" }
  $lantern = Part 'lantern01' 'tool.right' @() $true $false @() $regions (List ([ordered]@{ fragmentId = 'lantern'; layer = 'tool.right'; socket = 'hand.right'
    poses = (PartPoses $byView @('idle', 'walk', 'attack', 'death')) }))

  $parts = [ordered]@{ linen01 = $linen; short02 = $short; face01 = $face; lantern01 = $lantern }
  foreach ($id in $parts.Keys) { Save-Json $parts[$id] (Join-Path $meta "parts\$id.json") }
  $settler = [ordered]@{
    definitionId = 'settler'; familyId = 'human.small'
    slots = (List ([ordered]@{ slot = 'torso'; required = $true; fallback = 'linen01'; accepts = (List 'linen01') }) ([ordered]@{ slot = 'face'; accepts = (List 'face01') }) ([ordered]@{ slot = 'hair'; accepts = (List 'short02') }) ([ordered]@{ slot = 'head'; accepts = (List 'common:hat01') }) ([ordered]@{ slot = 'tool.right'; accepts = (List 'lantern01') }))
    representations = [ordered]@{ '2d' = 'small.v1' }
  }
  Save-Json $settler (Join-Path $meta 'definitions\settler.json')
  $definitions = List 'definitions/settler.json'
  $rigs = List 'rigs/small.v1.json'
  Save-Json $rigSmall (Join-Path $meta 'rigs\small.v1.json')
  if ($WithScout) {
    $scout = [ordered]@{
      definitionId = 'scout'; familyId = 'human.small'
      slots = (List ([ordered]@{ slot = 'torso'; required = $true; fallback = 'linen01'; accepts = (List 'linen01') }) ([ordered]@{ slot = 'face'; accepts = (List 'face01') }) ([ordered]@{ slot = 'hair'; accepts = (List 'short02') }))
      representations = [ordered]@{ '2d' = 'small8.v1' }
    }
    Save-Json $scout (Join-Path $meta 'definitions\scout.json')
    $definitions.Add('definitions/scout.json')
    Save-Json $rigSmall8 (Join-Path $meta 'rigs\small8.v1.json')
    $rigs.Add('rigs/small8.v1.json')
  }
  foreach ($name in $clips.Keys) { Save-Json $clips[$name] (Join-Path $meta "clips\$name.json") }
  $migrations = List
  if ($WithMigration) {
    Save-Json ([ordered]@{ schemaVersion = 1; catalogId = $CatalogId; from = '1.0.0'; to = $Version; parts = [ordered]@{}
                           reasons = [ordered]@{} }) (Join-Path $meta "migrations\1.0.0-$Version.json")
    $migrations.Add("migrations/1.0.0-$Version.json")
  }
  $manifest = [ordered]@{
    schemaVersion = 1; catalogId = $CatalogId; catalogVersion = $Version; shared = $false
    imports = (List ([ordered]@{ alias = 'common'; catalogId = 'fixture-common'; catalogVersion = '1.0.0'; manifest = 'Characters/Common/1.0.0/catalog.json'; exports = (List 'hat01') }))
    definitions = $definitions
    parts = (List 'parts/linen01.json' 'parts/short02.json' 'parts/face01.json' 'parts/lantern01.json')
    rigs2d = $rigs
    clips2d = (List 'clips/idle.json' 'clips/walk.json' 'clips/attack.json' 'clips/death.json')
    pages = (List ([ordered]@{ pageId = 'body'; texture = "$tex/body.png"; width = $bodySize[0]; height = $bodySize[1]; sha256 = $bodyHash }) ([ordered]@{ pageId = 'props'; texture = "$tex/props.png"; width = $propsSize[0]; height = $propsSize[1]; sha256 = $propsHash }))
    migrations = $migrations
  }
  Save-Json $manifest (Join-Path $meta 'catalog.json')
}

function Build-Common([string]$Root) {
  $content = Join-Path $Out $Root
  $meta = Join-Path $content 'Characters\Common\1.0.0'
  $hats = New-Canvas 64 16
  $r = @{ S = @(0, 0, 14, 6); E = @(14, 0, 14, 6); N = @(28, 0, 14, 6) }
  $side = @{ S = 'center'; E = 'right'; N = $null }
  foreach ($v in $r.Keys) { Box $hats $r[$v] @(160, 40, 40, 255) @(70, 10, 10, 255) @(255, 255, 255, 255) $side[$v] }
  $hash = Save-Png $hats (Join-Path $content 'Textures\Common\1.0.0\hats.png')
  $regions = [ordered]@{}; $byView = @{}
  foreach ($v in 'S', 'E', 'N') { $regions["hat.$($v.ToLowerInvariant())"] = Region 'hats' $r[$v] @(7, 10); $byView[$v] = "hat.$($v.ToLowerInvariant())" }
  # El sombrero tapa el pelo: declara la capa que oculta (04 seccion 4, orden y color).
  $hat = Part 'hat01' 'head' @() $true $true @('hair') $regions (List ([ordered]@{ fragmentId = 'hat'; layer = 'head.top'; socket = 'head'
    poses = (PartPoses $byView @('idle', 'walk', 'attack', 'death')) }))
  Save-Json $hat (Join-Path $meta 'parts\hat01.json')
  $manifest = [ordered]@{
    schemaVersion = 1; catalogId = 'fixture-common'; catalogVersion = '1.0.0'; shared = $true
    imports = (List); definitions = (List); parts = (List 'parts/hat01.json'); rigs2d = (List); clips2d = (List)
    pages = (List ([ordered]@{ pageId = 'hats'; texture = 'Common/1.0.0/hats.png'; width = 64; height = 16; sha256 = $hash }))
    migrations = (List)
  }
  Save-Json $manifest (Join-Path $meta 'catalog.json')
}

# --- Halves (5B.2B): un agente con piernas y torso que hacen acciones distintas, unidos por la pelvis (04 seccion 17) ---
function Build-Halves([string]$Root) {
  $content = Join-Path $Out $Root
  $meta = Join-Path $content 'Characters\Halves\1.0.0'
  $halfClips = [ordered]@{
    idle  = [ordered]@{ clipId = 'idle'; frames = 2; fps = 2; mode = 'loop'; mirror = $true; entryMarks = (List); marks = (List) }
    walk  = [ordered]@{ clipId = 'walk'; frames = 4; fps = 8; mode = 'loop'; mirror = $true; entryMarks = (List)
                        marks = (List ([ordered]@{ frame = 1; markId = 'step' }) ([ordered]@{ frame = 3; markId = 'step' })) }
    aim   = [ordered]@{ clipId = 'aim'; frames = 3; fps = 6; mode = 'once'; mirror = $true; entryMarks = (List 'raise'); marks = (List ([ordered]@{ frame = 2; markId = 'steady' })) }
    prone = [ordered]@{ clipId = 'prone'; frames = 2; fps = 2; mode = 'loop'; mirror = $true; entryMarks = (List); marks = (List) }
    crawl = [ordered]@{ clipId = 'crawl'; frames = 4; fps = 4; mode = 'loop'; mirror = $true; entryMarks = (List); marks = (List ([ordered]@{ frame = 2; markId = 'shuffle' })) }
    kick  = [ordered]@{ clipId = 'kick'; frames = 2; fps = 4; mode = 'once'; mirror = $true; entryMarks = (List); marks = (List ([ordered]@{ frame = 1; markId = 'hit' })) }
  }
  # La pelvis cambia con la accion y el cuadro, y cada pista tiene la suya: la union las hace coincidir en cada cuadro.
  $dx = @{ S = 0; SE = 1; E = 2; NE = 1; N = 0 }
  $views = @('S', 'SE', 'E', 'NE', 'N')
  $poses = [ordered]@{}
  foreach ($action in $halfClips.Keys) {
    $byView = [ordered]@{}
    foreach ($view in $views) {
      $frames = New-Object 'System.Collections.Generic.List[object]'
      for ($f = 0; $f -lt $halfClips[$action].frames; $f++) {
        $pelvis = switch ($action) {
          'idle' { @((16 + $dx[$view]), 30) }
          'walk' { @((16 + $dx[$view]), (30 - $f % 2)) }
          'aim' { @((16 + $dx[$view]), (32 - $f)) }
          'prone' { @((16 + $dx[$view]), 40) }
          'crawl' { @((16 + $dx[$view] + $f % 2), 40) }
          'kick' { @((16 + $dx[$view]), 31) }
        }
        # Al apuntar, la mano sube y se adelanta respecto de la pelvis: no coincide con la de andar.
        $hand = if ($action -eq 'aim') { @(($pelvis[0] + 6 + $dx[$view]), ($pelvis[1] - 6)) } else { @(($pelvis[0] + 4 + $dx[$view]), ($pelvis[1] - 4)) }
        $frames.Add([ordered]@{
          base = (List 16 44); pelvis = (List $pelvis[0] $pelvis[1])
          chest = (List $pelvis[0] ($pelvis[1] - 8)); hand = (List $hand[0] $hand[1])
        })
      }
      $byView[$view] = $frames
    }
    $poses[$action] = $byView
  }
  $order = [ordered]@{
    S = (List 'legs' 'torso' 'arm'); SE = (List 'legs' 'torso' 'arm'); E = (List 'legs' 'torso' 'arm'); NE = (List 'arm' 'legs' 'torso'); N = (List 'arm' 'legs' 'torso')
  }
  # Tumbado, el torso queda detras de las piernas; en N no se declara y manda el orden normal de la vista.
  $prone = [ordered]@{ S = (List 'torso' 'arm' 'legs'); SE = (List 'torso' 'arm' 'legs'); E = (List 'torso' 'arm' 'legs'); NE = (List 'arm' 'torso' 'legs') }
  $rig = [ordered]@{
    rigId = 'halves.v1'; revision = 1; projection = 'topdown'; scale = 1; canvas = (List 32 48); root = (List 16 44); directions = 8; hysteresis = 5
    sockets = (List ([ordered]@{ socketId = 'base' }) ([ordered]@{ socketId = 'pelvis'; parent = 'base' }) ([ordered]@{ socketId = 'chest'; parent = 'pelvis' }) ([ordered]@{ socketId = 'hand'; parent = 'chest' }))
    layers = (List 'legs' 'torso' 'arm'); order = $order
    actions = [ordered]@{ idle = 'idle'; walk = 'walk'; aim = 'aim'; prone = 'prone'; crawl = 'crawl'; kick = 'kick' }
    poses = $poses
    fallbacks = (List ([ordered]@{ view = 'SW'; from = 'SE'; operation = 'mirror' }) ([ordered]@{ view = 'W'; from = 'E'; operation = 'mirror' }) ([ordered]@{ view = 'NW'; from = 'NE'; operation = 'mirror' }))
    tracks = (List ([ordered]@{ trackId = 'lower'; layers = (List 'legs') }) ([ordered]@{ trackId = 'upper'; layers = (List 'torso' 'arm'); actions = (List 'idle' 'walk' 'aim' 'prone' 'crawl'); anchor = [ordered]@{ track = 'lower'; socket = 'pelvis' } }))
    postures = (List ([ordered]@{ track = 'lower'; actions = (List 'prone' 'crawl'); order = $prone }))
  }
  # Arte: piernas, torso y brazo de cada vista en una pagina; la marca blanca senala el frente.
  $page = New-Canvas 64 32
  $side = @{ S = 'center'; SE = 'right'; E = 'right'; NE = 'right'; N = $null }
  $legs = @{}; $torso = @{}; $arm = @{}
  for ($i = 0; $i -lt $views.Count; $i++) {
    $v = $views[$i]
    $legs[$v] = @(($i * 12), 0, 8, 14); $torso[$v] = @(($i * 12), 14, 10, 12); $arm[$v] = @(($i * 12), 26, 4, 6)
    Box $page $legs[$v] @(60, 90, 160, 255) @(20, 30, 70, 255) @(255, 255, 255, 255) $side[$v]
    Box $page $torso[$v] @(200, 200, 200, 255) @(80, 80, 80, 255) @(255, 255, 255, 255) $side[$v]
    Box $page $arm[$v] @(230, 180, 150, 255) @(120, 70, 50, 255) $null $null
  }
  $hash = Save-Png $page (Join-Path $content 'Textures\Halves\1.0.0\halves.png')
  $partPoses = {
    param([hashtable]$ByView, [string[]]$Actions)
    $result = [ordered]@{}
    foreach ($action in $Actions) {
      $views2 = [ordered]@{}
      foreach ($view in $views) { $views2[$view] = (Repeat $ByView[$view] $halfClips[$action].frames) }
      $result[$action] = $views2
    }
    return $result
  }
  # Las piernas van a la base (los pies) y el torso a su pelvis: el pivote del torso es el centro de su borde de abajo.
  $regions = [ordered]@{}; $byView = @{}
  foreach ($v in $views) { $regions["legs.$($v.ToLowerInvariant())"] = Region 'halves' $legs[$v] @(4, 13); $byView[$v] = "legs.$($v.ToLowerInvariant())" }
  $legsPart = [ordered]@{ partId = 'legs01'; slot = 'legs'; families = (List 'human.halves'); variants = (List 'standard'); channels = (List 'cloth'); visibilityEditable = $false
    representations = [ordered]@{ '2d' = [ordered]@{ mirror = $true; hides = (List); regions = $regions
      fragments = (List ([ordered]@{ fragmentId = 'legs'; layer = 'legs'; socket = 'base'; channel = 'cloth'; poses = (& $partPoses $byView @('idle', 'walk', 'aim', 'prone', 'crawl', 'kick')) })) } } }
  $regions = [ordered]@{}; $torsoView = @{}; $armView = @{}
  foreach ($v in $views) {
    $regions["torso.$($v.ToLowerInvariant())"] = Region 'halves' $torso[$v] @(5, 11); $torsoView[$v] = "torso.$($v.ToLowerInvariant())"
    $regions["arm.$($v.ToLowerInvariant())"] = Region 'halves' $arm[$v] @(2, 1); $armView[$v] = "arm.$($v.ToLowerInvariant())"
  }
  $upperActions = @('idle', 'walk', 'aim', 'prone', 'crawl')
  $torsoPart = [ordered]@{ partId = 'torso01'; slot = 'torso'; families = (List 'human.halves'); variants = (List 'standard'); channels = (List 'cloth'); visibilityEditable = $false
    representations = [ordered]@{ '2d' = [ordered]@{ mirror = $true; hides = (List); regions = $regions
      fragments = (List ([ordered]@{ fragmentId = 'torso'; layer = 'torso'; socket = 'pelvis'; channel = 'cloth'; poses = (& $partPoses $torsoView $upperActions) }) ([ordered]@{ fragmentId = 'arm'; layer = 'arm'; socket = 'hand'; poses = (& $partPoses $armView $upperActions) })) } } }
  Save-Json $legsPart (Join-Path $meta 'parts\legs01.json')
  Save-Json $torsoPart (Join-Path $meta 'parts\torso01.json')
  Save-Json ([ordered]@{
    definitionId = 'agent'; familyId = 'human.halves'
    slots = (List ([ordered]@{ slot = 'legs'; required = $true; fallback = 'legs01'; accepts = (List 'legs01') }) ([ordered]@{ slot = 'torso'; required = $true; fallback = 'torso01'; accepts = (List 'torso01') }))
    representations = [ordered]@{ '2d' = 'halves.v1' }
  }) (Join-Path $meta 'definitions\agent.json')
  Save-Json $rig (Join-Path $meta 'rigs\halves.v1.json')
  $clipFiles = List
  foreach ($name in $halfClips.Keys) { Save-Json $halfClips[$name] (Join-Path $meta "clips\$name.json"); $clipFiles.Add("clips/$name.json") }
  Save-Json ([ordered]@{
    schemaVersion = 1; catalogId = 'fixture-halves'; catalogVersion = '1.0.0'; shared = $false
    imports = (List); definitions = (List 'definitions/agent.json'); parts = (List 'parts/legs01.json' 'parts/torso01.json'); rigs2d = (List 'rigs/halves.v1.json')
    clips2d = $clipFiles
    pages = (List ([ordered]@{ pageId = 'halves'; texture = 'Halves/1.0.0/halves.png'; width = 64; height = 32; sha256 = $hash }))
    migrations = (List)
  }) (Join-Path $meta 'catalog.json')
}

if ($Which -contains 'A') {
  Build-Game 'A' 'FixtureA' 'fixture-a' '1.0.0' $false 'A' $true $false
  Build-Game 'A' 'FixtureA' 'fixture-a' '1.0.1' $true 'A' $true $true
}
if ($Which -contains 'B') { Build-Game 'B' 'FixtureB' 'fixture-b' '1.0.0' $false 'B' $false $false }
if ($Which -contains 'Common') { Build-Common 'Common' }
if ($Which -contains 'Halves') { Build-Halves 'Halves' }
Get-ChildItem $Out -Recurse -File | ForEach-Object { '{0,6}  {1}' -f $_.Length, $_.FullName.Substring($Out.Length + 1) }
