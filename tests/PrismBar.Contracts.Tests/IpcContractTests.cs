using System.Text.Json;

namespace PrismBar.Contracts.Tests;

public sealed class IpcContractTests
{
    [Fact]
    public void CommandEnvelopeSerializesTypedSettingsPayload()
    {
        var settings = PrismSettings.CreateDefault() with { ActiveMode = PrismModeIds.Transparent };
        var payload = JsonSerializer.SerializeToElement(settings, PrismJson.Options);
        var envelope = new IpcEnvelope
        {
            Kind = IpcKinds.Command,
            Name = IpcCommandNames.ApplySettings,
            RequestId = "req-1",
            Payload = payload,
        };

        var json = JsonSerializer.Serialize(envelope, PrismJson.Options);
        using var document = JsonDocument.Parse(json);
        var root = document.RootElement;

        Assert.Equal(IpcProtocol.Version, root.GetProperty("protocol").GetString());
        Assert.Equal("command", root.GetProperty("kind").GetString());
        Assert.Equal("applySettings", root.GetProperty("name").GetString());
        Assert.Equal("req-1", root.GetProperty("requestId").GetString());
        Assert.False(root.TryGetProperty("ok", out _));
        Assert.False(root.TryGetProperty("error", out _));
        Assert.Equal("transparent", root.GetProperty("payload").GetProperty("activeMode").GetString());
    }

    [Fact]
    public void ErrorResponseDeserializesIntoStructuredError()
    {
        const string json = """
            {"protocol":"prismbar.ipc/1","kind":"response","name":"applySettings","requestId":"req-2","ok":false,"error":{"code":"ModeNotFound","message":"Unknown taskbar mode","hresult":0}}
            """;

        var envelope = JsonSerializer.Deserialize<IpcEnvelope>(json, PrismJson.Options);

        Assert.NotNull(envelope);
        Assert.Equal("response", envelope.Kind);
        Assert.False(envelope.Ok);
        Assert.NotNull(envelope.Error);
        Assert.Equal("ModeNotFound", envelope.Error.Code);
        Assert.Equal("Unknown taskbar mode", envelope.Error.Message);
        Assert.Null(envelope.Payload);
    }

    [Fact]
    public void StatePayloadRoundTrips()
    {
        var state = new EngineStatePayload
        {
            ActiveMode = PrismModeIds.Acrylic,
            Applied = true,
            XamlAvailable = false,
            LastError = "XAML bridge unavailable",
        };

        var json = JsonSerializer.Serialize(state, PrismJson.Options);
        var restored = JsonSerializer.Deserialize<EngineStatePayload>(json, PrismJson.Options);

        Assert.Equal(state, restored);
        Assert.Contains("\"xamlAvailable\":false", json, StringComparison.Ordinal);
    }
}
