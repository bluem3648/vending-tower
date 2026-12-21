# Download the arena's ground and wall textures from Poly Haven (all CC0, https://polyhaven.com/license).
# Each goes to Textures/<id>/ as <id>_diff / _nor_gl / _rough .jpg. Run from anywhere:
#   powershell -File Art/Source/Arena/get_textures.ps1
$ErrorActionPreference = "Stop"; $ProgressPreference = "SilentlyContinue"
$root = Join-Path $PSScriptRoot "Textures"
# layout color -> Poly Haven id, resolution
$map = [ordered]@{
    road = "asphalt_02", 2; tile = "patterned_paving", 2; dirt = "dirt", 2; asphalt = "worn_asphalt", 2
    grass = "leafy_grass", 2; stone = "granite_tile", 1; wall = "concrete_block_wall", 1; building = "plastered_wall_03", 1
    terrace = "concrete_pavers", 1; stairs = "concrete_floor_02", 1; scaffold = "weathered_planks", 1
    concrete = "concrete_wall_008", 1; sand = "playground_sand", 1; hedge = "forest_leaves_02", 1
    wood = "wood_planks", 1; rail = "metal_plate", 1; container = "corrugated_iron_02", 1; roof = "clay_roof_tiles", 1
}
$done = @{}
foreach ($k in $map.Keys) {
    $id, $res = $map[$k]
    if ($done[$id]) { continue }; $done[$id] = $true
    $dir = Join-Path $root $id; New-Item -ItemType Directory -Force $dir | Out-Null
    $files = Invoke-RestMethod "https://api.polyhaven.com/files/$id"
    foreach ($m in @(@("Diffuse", "diff"), @("nor_gl", "nor_gl"), @("Rough", "rough"))) {
        $out = Join-Path $dir ("{0}_{1}.jpg" -f $id, $m[1])
        if (Test-Path $out) { continue }
        $url = $files.($m[0]).("{0}k" -f $res).jpg.url
        Invoke-WebRequest $url -OutFile $out
    }
    "{0,-10} {1}" -f $k, $id
}
$map.GetEnumerator() | ForEach-Object { [pscustomobject]@{ color = $_.Key; id = $_.Value[0] } } |
    ConvertTo-Json | Set-Content (Join-Path $root "textures.json") -Encoding utf8
