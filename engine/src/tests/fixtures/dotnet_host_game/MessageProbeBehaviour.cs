namespace DotnetHostGame;

/// <summary>
/// Fixture Behaviour that counts OnMessage invocations for cross-Object
/// Message e2e smoke (object_message_dotnet_test).
/// </summary>
public sealed class MessageProbeBehaviour : Blunder.Behaviour
{
    static readonly Blunder.TypedMessage<int, float> s_typedPing = new("TypedPing");

    public static int MessageCount;
    public static uint LastId;

    public override void OnMessage(Blunder.MessageId id, ReadOnlySpan<Blunder.MessageArg> args)
    {
        if (s_typedPing.Matches(id))
        {
            if (s_typedPing.TryMatch(id, args, out int i, out float f) &&
                i == 42 && Math.Abs(f - 2.5f) < 0.001f)
            {
                ++MessageCount;
                LastId = id.Value;
            }

            return;
        }

        ++MessageCount;
        LastId = id.Value;
    }
}
