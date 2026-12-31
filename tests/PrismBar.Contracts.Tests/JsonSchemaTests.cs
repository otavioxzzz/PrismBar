using System.Collections.Concurrent;
using System.Text.Json;
using System.Text.Json.Nodes;
using Json.Schema;

namespace PrismBar.Contracts.Tests;

public sealed class JsonSchemaTests
{
    // JsonSchema.Net registers schemas by $id in a global registry, so each schema
    // file must be loaded at most once per test process.
    private static readonly ConcurrentDictionary<string, JsonSchema> SchemaCache = new(StringComparer.OrdinalIgnoreCase);

    private static string SchemaPath(string name) => Path.Combine(AppContext.BaseDirectory, "Schemas", name);

    private static JsonSchema LoadSchema(string name) =>
        SchemaCache.GetOrAdd(name, static key => JsonSchema.FromFile(SchemaPath(key)));

    private static void AssertValid(JsonSchema schema, string json)
    {
        using var document = JsonDocument.Parse(json);
        var results = schema.Evaluate(document.RootElement);
        Assert.True(results.IsValid, $"Expected valid document: {json}");
    }

    private static void AssertInvalid(JsonSchema schema, string json)
    {
        using var document = JsonDocument.Parse(json);
        var results = schema.Evaluate(document.RootElement);
        Assert.False(results.IsValid, $"Expected invalid document: {json}");
    }

    [Fact]
    public void DefaultSettingsConformToSettingsSchema()
    {
        var schema = LoadSchema("settings.schema.json");
        var defaultJson = File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "defaults", "settings.default.json"));

        AssertValid(schema, defaultJson);

        var serialized = JsonSerializer.Serialize(PrismSettings.CreateDefault(), PrismJson.Options);
        AssertValid(schema, serialized);
    }

    [Fact]
    public void SettingsSchemaRejectsLegacyOrUnsafeDocuments()
    {
        var schema = LoadSchema("settings.schema.json");
        var valid = JsonSerializer.Serialize(PrismSettings.CreateDefault(), PrismJson.Options);

        AssertInvalid(schema, valid.Replace("\"restoreOnExit\":true", "\"restoreOnExit\":false", StringComparison.Ordinal));
        AssertInvalid(schema, valid.Replace("\"activeMode\":\"default\"", "\"activeMode\":\"legacy\"", StringComparison.Ordinal));
        AssertInvalid(schema, valid.Replace("\"activeMode\":\"default\"", "\"activeMode\":\"transparent\"", StringComparison.Ordinal));
        AssertInvalid(schema, valid.Replace("\"activeMode\":\"default\"", "\"activeMode\":\"mica\"", StringComparison.Ordinal));
        AssertInvalid(schema, valid.Replace("\"tintColor\":\"#202020\"", "\"tintColor\":\"red\"", StringComparison.Ordinal));

        var withUnknownProperty = JsonNode.Parse(valid)!.AsObject();
        withUnknownProperty["iniPath"] = "prismbar.ini";
        AssertInvalid(schema, withUnknownProperty.ToJsonString());
    }

    [Fact]
    public void SettingsSchemaTreatsLiquidGlassAsOptionalWithValidatedBounds()
    {
        var schema = LoadSchema("settings.schema.json");
        var defaultJson = File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "defaults", "settings.default.json"));

        // Older v2 documents without liquidGlass remain valid.
        var withoutSection = JsonNode.Parse(defaultJson)!.AsObject();
        withoutSection.Remove("liquidGlass");
        AssertValid(schema, withoutSection.ToJsonString());

        // Partial and fully specified sections are valid.
        var partial = JsonNode.Parse(defaultJson)!.AsObject();
        partial["liquidGlass"] = JsonNode.Parse("""{"specularIntensity":0.35}""");
        AssertValid(schema, partial.ToJsonString());

        var disabled = JsonNode.Parse(defaultJson)!.AsObject();
        disabled["liquidGlass"] = JsonNode.Parse("""{"specularIntensity":0.0,"trayCapsule":false}""");
        AssertValid(schema, disabled.ToJsonString());

        // Invalid ranges, types and unknown keys are rejected.
        foreach (var invalid in new[]
                 {
                     """{"specularIntensity":-0.1}""",
                     """{"specularIntensity":1.01}""",
                     """{"specularIntensity":"bright"}""",
                     """{"specularIntensity":0.5,"trayCapsule":"yes"}""",
                     """{"specularIntensity":0.5,"legacyIni":true}""",
                 })
        {
            var candidate = JsonNode.Parse(defaultJson)!.AsObject();
            candidate["liquidGlass"] = JsonNode.Parse(invalid);
            AssertInvalid(schema, candidate.ToJsonString());
        }

        var nonObject = JsonNode.Parse(defaultJson)!.AsObject();
        nonObject["liquidGlass"] = JsonNode.Parse("[]");
        AssertInvalid(schema, nonObject.ToJsonString());
    }

    [Fact]
    public void ModesCatalogMatchesCanonicalModeIds()
    {
        var catalogPath = SchemaPath("modes.json");
        var catalog = JsonNode.Parse(File.ReadAllText(catalogPath))!.AsObject();
        var modes = catalog["modes"]!.AsArray();

        var catalogIds = modes.Select(mode => mode!["id"]!.GetValue<string>()).ToArray();
        Assert.Equal(PrismModeIds.All, catalogIds);

        var settingsSchema = LoadSchema("settings.schema.json");
        var defaultSettings = PrismSettings.CreateDefault();
        foreach (var id in catalogIds)
        {
            var json = JsonSerializer.Serialize(defaultSettings with { ActiveMode = id }, PrismJson.Options);
            AssertValid(settingsSchema, json);
        }
    }

    [Fact]
    public void ModesCatalogDescribesDistinctBlurAndAcrylicRecipes()
    {
        var catalogPath = SchemaPath("modes.json");
        var catalog = JsonNode.Parse(File.ReadAllText(catalogPath))!.AsObject();
        var modes = catalog["modes"]!.AsArray();

        var blur = modes.Single(mode => mode!["id"]!.GetValue<string>() == PrismModeIds.Blur)!;
        var acrylic = modes.Single(mode => mode!["id"]!.GetValue<string>() == PrismModeIds.Acrylic)!;

        var blurDescription = blur["description"]!.GetValue<string>();
        var acrylicDescription = acrylic["description"]!.GetValue<string>();

        Assert.True(blur["usesXamlDiagnostics"]!.GetValue<bool>());
        Assert.True(acrylic["usesXamlDiagnostics"]!.GetValue<bool>());
        Assert.True(blur["supportsTint"]!.GetValue<bool>());
        Assert.True(acrylic["supportsTint"]!.GetValue<bool>());
        Assert.NotEqual(blurDescription, acrylicDescription);
        Assert.Contains("0% = desfoque puro", blurDescription, StringComparison.Ordinal);
        Assert.Contains("TintOpacity 0.00 a 0.65", blurDescription, StringComparison.Ordinal);
        Assert.Contains("TintLuminosityOpacity 0.00 a 0.55", blurDescription, StringComparison.Ordinal);
        Assert.Contains("BackgroundStroke transparente", blurDescription, StringComparison.Ordinal);
        Assert.Contains("0% = desfoque puro", acrylicDescription, StringComparison.Ordinal);
        Assert.Contains("TintOpacity 0.00 a 0.45", acrylicDescription, StringComparison.Ordinal);
        Assert.Contains("TintLuminosityOpacity 0.00 a 0.18", acrylicDescription, StringComparison.Ordinal);
        Assert.Contains("BackgroundStroke", acrylicDescription, StringComparison.Ordinal);
    }

    [Fact]
    public void ModesCatalogDescribesLiquidGlassVariants()
    {
        var catalogPath = SchemaPath("modes.json");
        var catalog = JsonNode.Parse(File.ReadAllText(catalogPath))!.AsObject();
        var modes = catalog["modes"]!.AsArray();

        var light = modes.Single(mode => mode!["id"]!.GetValue<string>() == PrismModeIds.LiquidGlassLight)!;
        var dark = modes.Single(mode => mode!["id"]!.GetValue<string>() == PrismModeIds.LiquidGlassDark)!;

        Assert.Equal("Liquid Glass (Claro)", light["displayName"]!.GetValue<string>());
        Assert.Equal("Liquid Glass (Escuro)", dark["displayName"]!.GetValue<string>());
        Assert.True(light["usesXamlDiagnostics"]!.GetValue<bool>());
        Assert.True(dark["usesXamlDiagnostics"]!.GetValue<bool>());
        Assert.True(light["supportsTint"]!.GetValue<bool>());
        Assert.True(dark["supportsTint"]!.GetValue<bool>());

        var lightDescription = light["description"]!.GetValue<string>();
        var darkDescription = dark["description"]!.GetValue<string>();
        Assert.NotEqual(lightDescription, darkDescription);

        foreach (var description in new[] { lightDescription, darkDescription })
        {
            Assert.Contains("BackgroundSource::Backdrop", description, StringComparison.Ordinal);
            Assert.Contains("0% = desfoque puro", description, StringComparison.Ordinal);
            Assert.Contains("RadiusX = RadiusY = Height / 2", description, StringComparison.Ordinal);
            Assert.Contains("borda externa orgânica de 1.25 px", description, StringComparison.Ordinal);
            Assert.Contains("StrokeThickness 1.25", description, StringComparison.Ordinal);
            Assert.Contains("#06FFFFFF", description, StringComparison.Ordinal);
            Assert.Contains("lente convexa interna (#42FFFFFF no topo até #00FFFFFF)", description, StringComparison.Ordinal);
            Assert.Contains("bisel interno sutil de 0.6 px", description, StringComparison.Ordinal);
            Assert.Contains("BackgroundStroke", description, StringComparison.Ordinal);
            Assert.Contains("#38000000", description, StringComparison.Ordinal);
            Assert.Contains("#85FFFFFF", description, StringComparison.Ordinal);
            Assert.Contains("#2AFFFFFF", description, StringComparison.Ordinal);
            Assert.Contains("#18000000", description, StringComparison.Ordinal);
            Assert.Contains("#B8FFFFFF", description, StringComparison.Ordinal);
            Assert.Contains("#38FFFFFF", description, StringComparison.Ordinal);
            Assert.Contains("#75FFFFFF", description, StringComparison.Ordinal);
            Assert.Contains("1.15 px", description, StringComparison.Ordinal);
            Assert.Contains("brilho interno superior #30FFFFFF", description, StringComparison.Ordinal);
            Assert.Contains("DropShadow", description, StringComparison.Ordinal);
            Assert.Contains("ThemeShadow", description, StringComparison.Ordinal);
            Assert.Contains("Translation(0, 0, 16)", description, StringComparison.Ordinal);
            Assert.Contains("reflexo especular", description, StringComparison.Ordinal);
            Assert.Contains("TaskListButton", description, StringComparison.Ordinal);
            Assert.Contains("ExperienceToggleButton", description, StringComparison.Ordinal);
            Assert.Contains("mola de ~220 ms", description, StringComparison.Ordinal);
            Assert.Contains("expansão de 2 px", description, StringComparison.Ordinal);
            Assert.Contains("RunningIndicator permanecem visíveis", description, StringComparison.Ordinal);
            Assert.Contains("bandeja/relógio", description, StringComparison.Ordinal);
            Assert.Contains("Height = ParentHeight - 4", description, StringComparison.Ordinal);
            Assert.Contains("Liquid Glass 2.0", description, StringComparison.Ordinal);
            Assert.Contains("camada de vibrance em SpriteVisual", description, StringComparison.Ordinal);
            Assert.Contains("refração lateral de 8 px", description, StringComparison.Ordinal);
            Assert.Contains("micro brilhos especulares", description, StringComparison.Ordinal);
            Assert.Contains("Translation(0, 0, 8)", description, StringComparison.Ordinal);
            Assert.Contains("opacidade 0.82", description, StringComparison.Ordinal);
        }

        Assert.Contains("TintOpacity 0.00 a 0.06", lightDescription, StringComparison.Ordinal);
        Assert.Contains("TintLuminosityOpacity 0.00 a 0.15", lightDescription, StringComparison.Ordinal);
        Assert.Contains("#FFFFFF", lightDescription, StringComparison.Ordinal);
        Assert.Contains("#A8FFFFFF", lightDescription, StringComparison.Ordinal);
        Assert.Contains("#65FFFFFF", lightDescription, StringComparison.Ordinal);
        Assert.Contains("Pílula de cristal interna (#42FFFFFF", lightDescription, StringComparison.Ordinal);
        Assert.Contains("TintOpacity 0.00 a 0.14", darkDescription, StringComparison.Ordinal);
        Assert.Contains("TintLuminosityOpacity 0.00 a 0.18", darkDescription, StringComparison.Ordinal);
        Assert.Contains("#0B0E14", darkDescription, StringComparison.Ordinal);
        Assert.Contains("#78FFFFFF", darkDescription, StringComparison.Ordinal);
        Assert.Contains("#45FFFFFF", darkDescription, StringComparison.Ordinal);
        Assert.Contains("Pílula de cristal interna (#2EFFFFFF", darkDescription, StringComparison.Ordinal);
    }

    [Fact]
    public void IpcSchemaAcceptsTypedCommandResponseAndEventEnvelopes()
    {
        var schema = LoadSchema("ipc.schema.json");

        AssertValid(schema, """
            {"protocol":"prismbar.ipc/1","kind":"command","name":"applySettings","requestId":"req-1","payload":{}}
            """);
        AssertValid(schema, """
            {"protocol":"prismbar.ipc/1","kind":"response","name":"getState","requestId":"req-1","ok":true,"payload":{"activeMode":"default","applied":true}}
            """);
        AssertValid(schema, """
            {"protocol":"prismbar.ipc/1","kind":"response","name":"restore","requestId":"req-1","ok":false,"error":{"code":"IoError","message":"disk full","hresult":0}}
            """);
        AssertValid(schema, """
            {"protocol":"prismbar.ipc/1","kind":"event","name":"stateChanged","payload":{"activeMode":"acrylic","applied":true}}
            """);
    }

    [Fact]
    public void IpcSchemaRejectsMalformedEnvelopes()
    {
        var schema = LoadSchema("ipc.schema.json");

        AssertInvalid(schema, """
            {"protocol":"prismbar.ipc/999","kind":"command","name":"ping","requestId":"req-1"}
            """);
        AssertInvalid(schema, """
            {"protocol":"prismbar.ipc/1","kind":"command","name":"ping"}
            """);
        AssertInvalid(schema, """
            {"protocol":"prismbar.ipc/1","kind":"response","name":"ping","requestId":"req-1","ok":false}
            """);
        AssertInvalid(schema, """
            {"protocol":"prismbar.ipc/1","kind":"event","name":"unknownEvent","payload":{}}
            """);
    }
}
