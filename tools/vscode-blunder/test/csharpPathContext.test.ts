import assert from 'node:assert/strict';
import { test } from 'node:test';
import {
  getLiteralOrConstContextAtOffset,
  scanDocumentCallSites,
  stripCommentsPreservingPositions,
} from '../src/csharpPathContext';

test('scanDocumentCallSites detects all mapped Blunder.Api signatures', () => {
  const code = `
using Blunder;
public class SampleBehaviour : Behaviour
{
    [BehaviourClipName]
    public string IdleClip = "idle";
    public string PlainField = "not_a_clip";

    public override void Ready()
    {
        var a = ObjectHandle.Find("Hero");
        WorldContent.ShowLabel("Hero", "Hello");
        WorldContent.ShowLabel(42UL, "Ignored");
        var g1 = ObjectHandle.FindObjectsInGroup("Player");
        var g2 = Physics.FindObjectsInGroup("Enemy");
        var g3 = WalkMotion.FirstInGroup("Companion");
        LeashSim.SetDefaultGroups("Player", "Handler");
        PlayShell.PlayVideo("Assets/Videos/intro.mp4", false);
        PlayShell.SetWorldPrompt(0, true, "Assets/Textures/prompt.png", default);
        PlayHud.SetImage("icon", "Assets/Textures/icon.png");
        PlayShell.PlayClip("sfx/step.wav", 0, default, false, false);
        a?.IsInGroup("Player");
        a?.AddGroup("Dynamic");
        anim.Play("walk");
        anim.SetSlot(1, "run");
        tree.Travel("Idle");
        tree.AssetGuid = "11111111-2222-3333-4444-555555555555";
        ObjectHandle.Create("Ignored", default, default, default);
        // ObjectHandle.Find("InLineComment");
        /* ObjectHandle.Find("InBlockComment"); */
        var interp = ObjectHandle.Find($"Hero_{idx}");
    }
}
`;

  const hits = scanDocumentCallSites(code);
  const summary = hits.map((h) => `${h.callSite.kind}:${h.value}:${h.callSite.confidence}`);

  assert.deepEqual(summary, [
    'clip:idle:heuristic',
    'entity:Hero:high',
    'entity:Hero:high',
    'group:Player:high',
    'group:Enemy:high',
    'group:Companion:high',
    'group:Player:high',
    'group:Handler:high',
    'asset:video:Assets/Videos/intro.mp4:high',
    'asset:image:Assets/Textures/prompt.png:high',
    'asset:image:Assets/Textures/icon.png:high',
    'audio:sfx/step.wav:high',
    'groupNoDiag:Player:heuristic',
    'groupNoDiag:Dynamic:heuristic',
    'clip:walk:heuristic',
    'clip:run:heuristic',
    'animState:Idle:heuristic',
    'guid:11111111-2222-3333-4444-555555555555:heuristic',
  ]);
});

test('stripCommentsPreservingPositions preserves exact string length and offsets', () => {
  const src = `// comment\n/* block */ var x = ObjectHandle.Find("Hero");`;
  const clean = stripCommentsPreservingPositions(src);
  assert.equal(clean.length, src.length);
  assert.ok(clean.includes('"Hero"'));
  assert.ok(!clean.includes('comment'));
  assert.ok(!clean.includes('block'));
});

test('getLiteralOrConstContextAtOffset handles verbatim paths, multi-line calls, and local const strings', () => {
  const code = `
public class Sample : Behaviour
{
    const string IntroVideo = @"Assets/Videos/intro.mp4";
    public override void Ready()
    {
        PlayShell.PlayVideo(
            IntroVideo,
            loop: false
        );
        PlayShell.SetWorldPrompt(
            0,
            true,
            @"Assets/Textures/prompt.png",
            default
        );
    }
}`;

  const constOffset = code.indexOf('IntroVideo,') + 2;
  const constCtx = getLiteralOrConstContextAtOffset(code, constOffset);
  assert.ok(constCtx);
  assert.equal(constCtx.callSite.kind, 'asset:video');
  assert.equal(constCtx.value, 'Assets/Videos/intro.mp4');

  const promptOffset = code.indexOf('Assets/Textures/prompt.png') + 5;
  const promptCtx = getLiteralOrConstContextAtOffset(code, promptOffset);
  assert.ok(promptCtx);
  assert.equal(promptCtx.callSite.kind, 'asset:image');
  assert.equal(promptCtx.value, 'Assets/Textures/prompt.png');
});
