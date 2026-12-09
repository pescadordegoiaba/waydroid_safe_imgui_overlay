using Il2CppDumper;

if (args.Length != 3)
{
    Console.Error.WriteLine("uso: CriticalOps.Il2CppDump <libil2cpp.so> <global-metadata.dat> <saida>");
    return 2;
}

var result = Il2CppDumperApi.Run(new Il2CppDumperRequest
{
    Il2CppBinaryPath = Path.GetFullPath(args[0]),
    MetadataPath = Path.GetFullPath(args[1]),
    OutputDirectory = Path.GetFullPath(args[2]),
    GenerateStruct = true,
    GenerateDummyDll = false,
    ForceDump = true,
}, Console.WriteLine);

var dumpPath = Path.Combine(Path.GetFullPath(args[2]), "dump.cs");
if (!result.Success || !File.Exists(dumpPath) || new FileInfo(dumpPath).Length == 0)
{
    Console.Error.WriteLine(result.ErrorMessage ?? "Il2CppDumper nao produziu dump.cs");
    return 1;
}

Console.WriteLine($"dump.cs={dumpPath}");
return 0;
