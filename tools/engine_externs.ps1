# Writes the managed externs (InternalCall methods) of a Unity install's Windows IL2CPP player, for
# build\gamecheck.exe --engine-externs: a game build strips the externs its own code never calls, so the
# game's dump cannot prove those icalls' shapes, and the engine's own assemblies for the same Unity version can.
# The first line is "# unity <version>" (from the editor's product version), then one line per extern:
# "<Namespace.Class>::<name> <static|instance> <return type> (<type>, <type>)", types as .NET reflection names
# them, a by-reference parameter (ref, in or out) ending in "&" and a generic's arguments separated by "," alone.
# It only reads the install. With -IfConfigured it exits quietly when no Unity is given.
# usage: tools\engine_externs.ps1 [-Unity <Unity.exe>] -Out <file> [-IfConfigured]
param([string]$Unity = $env:PM_UNITY, [Parameter(Mandatory)][string]$Out, [switch]$IfConfigured)
$ErrorActionPreference = 'Stop'

if (-not $Unity) {
  Write-Host 'Engine externs: not configured (set PM_UNITY to the Unity editor of the game build''s version).'
  if ($IfConfigured) { exit 0 }
  exit 2
}
$editor = Get-Item -LiteralPath $Unity
# The product version reads "6000.0.71f1_907bc2d768b5": the version, then the source revision.
$version = ($editor.VersionInfo.ProductVersion -split '_')[0]
if (-not $version) { throw "$Unity names no Unity version." }
$managed = Join-Path $editor.DirectoryName `
  'Data\PlaybackEngines\windowsstandalonesupport\Variations\win64_player_nondevelopment_il2cpp\Data\Managed'
$modules = @(Get-ChildItem -LiteralPath $managed -Recurse -Filter 'UnityEngine*.dll' -ErrorAction SilentlyContinue)
if (-not $modules) { throw "No Windows IL2CPP player assemblies under $managed (install Windows build support)." }

# The modules reference each other and the player's own mscorlib: resolve those from the player's folder. The handler
# is compiled, not a script block: a script block re-enters PowerShell inside the runtime's own resource lookups, which
# ask the handler again without end.
if (-not ('PmEngineExterns.PlayerAssemblies' -as [type])) {
  Add-Type -TypeDefinition @'
namespace PmEngineExterns {
  public static class PlayerAssemblies {
    static System.Collections.Generic.Dictionary<string, string> byName_ = new System.Collections.Generic.Dictionary<string, string>();
    static System.ResolveEventHandler handler_ = Resolve;
    public static void Begin(string folder) {
      byName_.Clear();
      foreach (string file in System.IO.Directory.GetFiles(folder, "*.dll", System.IO.SearchOption.AllDirectories))
        byName_[System.IO.Path.GetFileNameWithoutExtension(file)] = file;
      System.AppDomain.CurrentDomain.AssemblyResolve += handler_;
    }
    public static void End() { System.AppDomain.CurrentDomain.AssemblyResolve -= handler_; }
    static System.Reflection.Assembly Resolve(object sender, System.ResolveEventArgs request) {
      string name = new System.Reflection.AssemblyName(request.Name).Name;
      string file;
      return name != null && byName_.TryGetValue(name, out file) ? System.Reflection.Assembly.LoadFrom(file) : null;
    }
  }
}
'@
}
[PmEngineExterns.PlayerAssemblies]::Begin($managed)

function Format-Type([Type]$type) {
  if ($type.IsByRef) { return (Format-Type $type.GetElementType()) + '&' }
  if ($type.IsArray) { return (Format-Type $type.GetElementType()) + '[' + (',' * ($type.GetArrayRank() - 1)) + ']' }
  if ($type.IsPointer) { return (Format-Type $type.GetElementType()) + '*' }
  if ($type.IsGenericParameter) { return $type.Name }
  $name = if ($type.IsNested) { (Format-Type $type.DeclaringType) + '/' + $type.Name } elseif ($type.Namespace) {
    "$($type.Namespace).$($type.Name)" } else { $type.Name }
  if ($type.IsGenericType) {
    $name = ($name -replace '`\d+$', '') + '<' + (($type.GetGenericArguments() | ForEach-Object { Format-Type $_ }) -join ',') + '>'
  }
  return $name
}

$flags = [System.Reflection.BindingFlags]'Public,NonPublic,Static,Instance,DeclaredOnly'
$internal = [System.Reflection.MethodImplAttributes]::InternalCall
$lines = [System.Collections.Generic.List[string]]::new()
try {
  foreach ($module in $modules) {
    $assembly = [System.Reflection.Assembly]::LoadFrom($module.FullName)
    try { $types = $assembly.GetTypes() }
    catch [System.Reflection.ReflectionTypeLoadException] { $types = $_.Exception.Types | Where-Object { $_ } }
    foreach ($type in $types) {
      foreach ($method in $type.GetMethods($flags)) {
        if (-not ($method.MethodImplementationFlags -band $internal)) { continue }
        $params = ($method.GetParameters() | ForEach-Object { Format-Type $_.ParameterType }) -join ', '
        $kind = if ($method.IsStatic) { 'static' } else { 'instance' }
        $lines.Add(('{0}::{1} {2} {3} ({4})' -f ((Format-Type $type) -replace '<.*$', ''), $method.Name, $kind,
            (Format-Type $method.ReturnType), $params))
      }
    }
  }
} finally { [PmEngineExterns.PlayerAssemblies]::End() }
if (-not $lines.Count) { throw "The assemblies under $managed declare no externs." }
$sorted = @($lines | Sort-Object -Unique)
Set-Content -LiteralPath $Out -Value (@("# unity $version") + $sorted) -Encoding utf8NoBOM
Write-Host "Engine externs: $($sorted.Count) from Unity $version."
