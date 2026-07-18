using Il2CppDumper;
using System.Collections;
using System.Reflection;

if (args.Length is not (3 or 5))
{
    Console.Error.WriteLine(
        "usage: Il2CppDumpRunner <libil2cpp.so> <global-metadata.dat> <output-dir> " +
        "[code-registration-hex metadata-registration-hex]"
    );
    return 2;
}

var outputDirectory = Path.GetFullPath(args[2]);
Directory.CreateDirectory(outputDirectory);

// Il2CppDecompiler concatenates the directory and filename directly.
outputDirectory = Path.TrimEndingDirectorySeparator(outputDirectory)
    + Path.DirectorySeparatorChar;

if (args.Length == 5)
{
    var codeRegistration = Convert.ToUInt64(args[3].TrimStart('0', 'x', 'X'), 16);
    var metadataRegistration = Convert.ToUInt64(args[4].TrimStart('0', 'x', 'X'), 16);
    using var metadataStream = new MemoryStream(File.ReadAllBytes(Path.GetFullPath(args[1])));
    using var binaryStream = new MemoryStream(File.ReadAllBytes(Path.GetFullPath(args[0])));
    var metadata = new Metadata(metadataStream);
    var il2Cpp = new Elf64(binaryStream);
    il2Cpp.SetProperties(metadata.Version, metadata.metadataUsagesCount);
    Console.WriteLine($"CodeRegistration : {codeRegistration:x}");
    Console.WriteLine($"MetadataRegistration : {metadataRegistration:x}");
    il2Cpp.Init(codeRegistration, metadataRegistration);
    var remappedGenericTypes = 0;
    foreach (var type in il2Cpp.types.Where(
        type => type.type is Il2CppTypeEnum.IL2CPP_TYPE_VAR or Il2CppTypeEnum.IL2CPP_TYPE_MVAR
    ))
    {
        var containerIndex = type.data.genericParameterIndex;
        if (containerIndex >= 0 && containerIndex < metadata.genericContainers.Length)
        {
            type.data.dummy = (ulong)metadata.genericContainers[containerIndex].genericParameterStart;
            remappedGenericTypes++;
        }
    }
    Console.WriteLine($"Remapped Unity 6 generic types: {remappedGenericTypes}");
    Console.WriteLine("Dumping...");
    var executor = new Il2CppExecutor(metadata, il2Cpp);
    var skippedInvalidDefaults = 0;
    foreach (var dictionaryName in new[]
    {
        "fieldDefaultValuesDic",
        "parameterDefaultValuesDic",
    })
    {
        var dictionary = (IDictionary?)typeof(Metadata)
            .GetField(dictionaryName, BindingFlags.Instance | BindingFlags.NonPublic)
            ?.GetValue(metadata);
        if (dictionary is null)
        {
            continue;
        }
        foreach (DictionaryEntry entry in dictionary)
        {
            var value = entry.Value;
            var valueType = value?.GetType();
            var typeIndexField = valueType?.GetField("typeIndex");
            var dataIndexField = valueType?.GetField("dataIndex");
            if (value is null || typeIndexField is null || dataIndexField is null)
            {
                continue;
            }
            var typeIndex = (int)typeIndexField.GetValue(value)!;
            var dataIndex = (int)dataIndexField.GetValue(value)!;
            if (dataIndex < 0)
            {
                continue;
            }
            try
            {
                executor.TryGetDefaultValue(typeIndex, dataIndex, out _);
            }
            catch
            {
                dataIndexField.SetValue(value, -1);
                skippedInvalidDefaults++;
            }
        }
    }
    Console.WriteLine($"Skipped invalid protected defaults: {skippedInvalidDefaults}");
    var decompiler = new Il2CppDecompiler(executor);
    decompiler.Decompile(
        new Config
        {
            DumpMethod = true,
            DumpField = true,
            DumpProperty = true,
            DumpAttribute = false,
            DumpFieldOffset = true,
            DumpMethodOffset = true,
            DumpTypeDefIndex = true,
            GenerateStruct = false,
            GenerateDummyDll = false,
            RequireAnyKey = false,
        },
        outputDirectory
    );
    Console.WriteLine("Done!");
}
else
{
    var result = Il2CppDumperApi.Run(
        new Il2CppDumperRequest
        {
            Il2CppBinaryPath = Path.GetFullPath(args[0]),
            MetadataPath = Path.GetFullPath(args[1]),
            OutputDirectory = outputDirectory,
            GenerateStruct = false,
            GenerateDummyDll = false,
        },
        Console.WriteLine
    );

    if (!result.Success)
    {
        Console.Error.WriteLine(result.ErrorMessage);
        return 1;
    }
}

Console.WriteLine(Path.Combine(outputDirectory, "dump.cs"));
return 0;
