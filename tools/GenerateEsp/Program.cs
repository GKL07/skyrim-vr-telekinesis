using Mutagen.Bethesda;
using Mutagen.Bethesda.Plugins;
using Mutagen.Bethesda.Plugins.Binary.Parameters;
using Mutagen.Bethesda.Skyrim;

var outputPath = args.Length > 0 ? args[0] : "DualTelekinesisVR.esp";
var outputDir = Path.GetDirectoryName(Path.GetFullPath(outputPath));
if (!string.IsNullOrEmpty(outputDir))
{
    Directory.CreateDirectory(outputDir);
}

var modKey = ModKey.FromFileName("DualTelekinesisVR.esp");
var skyrimEsm = ModKey.FromFileName("Skyrim.esm");

var mod = new SkyrimMod(modKey, SkyrimRelease.SkyrimSE);
mod.ModHeader.Author = "GKL07";
mod.ModHeader.Description = "Dual-hand VR telekinesis spell with instant ragdoll, exact-bone grabbing, 0.2s weight delay, wrist twist pull/push, throwing, and physics impact damage.";
mod.ModHeader.Flags |= SkyrimModHeader.HeaderFlag.Small;

var effectFormKey = new FormKey(modKey, 0x000800);
var spellFormKey = new FormKey(modKey, 0x000801);
var eitherHandFormKey = new FormKey(skyrimEsm, 0x00013F44);

static ConditionFloat CreateNeverApplyCondition() => new()
{
    CompareOperator = CompareOperator.GreaterThan,
    ComparisonValue = 100.0f,
    Data = new GetRandomPercentConditionData
    {
        RunOnType = Condition.RunOnType.Subject,
    },
};

var mgef = new MagicEffect(effectFormKey, SkyrimRelease.SkyrimSE)
{
    EditorID = "DTVR_TelekinesisEffect",
    Name = "VR Telekinesis",
    Description = "Channel telekinetic force through this hand to grab, reel, slam, and throw NPCs, creatures, or objects.",
    Flags = MagicEffect.Flag.NoRecast
        | MagicEffect.Flag.NoHitEvent
        | MagicEffect.Flag.NoHitEffect
        | MagicEffect.Flag.NoDuration
        | MagicEffect.Flag.NoMagnitude
        | MagicEffect.Flag.NoArea
        | MagicEffect.Flag.HideInUI,
    BaseCost = 1.0f,
    MagicSkill = ActorValue.Alteration,
    ResistValue = ActorValue.None,
    CastType = CastType.Concentration,
    TargetType = TargetType.TargetActor,
    Archetype = new MagicEffectArchetype
    {
        Type = MagicEffectArchetype.TypeEnum.Script,
    },
    DualCastScale = 1.0f,
    CastingSoundLevel = SoundLevel.Normal,
};
// Prevents Skyrim's TargetActor concentration caster from instantiating/expiring ScriptEffect on held NPCs 90-180x/sec
// while still allowing Skyrim VR to render the native 3D ranged spell aiming crosshair on both hands.
mgef.Conditions.Add(CreateNeverApplyCondition());
mod.MagicEffects.Add(mgef);

var spell = new Spell(spellFormKey, SkyrimRelease.SkyrimSE)
{
    EditorID = "DTVR_TelekinesisSpell",
    Name = "Telekinesis (VR)",
    Description = "Hold Trigger to grab any NPC, creature, or physics object at the exact spot you aim at. Can be equipped in one or both hands independently. Tilt palm up to pull closer or palm down to push farther; release while swinging to throw.",
    EquipmentType = eitherHandFormKey.ToNullableLink<IEquipTypeGetter>(),
    BaseCost = 1,
    Flags = SpellDataFlag.ManualCostCalc | SpellDataFlag.NoDualCastModification,
    Type = SpellType.Spell,
    ChargeTime = 0.0f,
    CastType = CastType.Concentration,
    TargetType = TargetType.TargetActor,
    CastDuration = 0.0f,
    Range = 1800.0f,
};
var spellEffect = new Effect
{
    BaseEffect = mgef.ToNullableLink<IMagicEffectGetter>(),
    Data = new EffectData
    {
        Magnitude = 0.0f,
        Area = 0,
        Duration = 0,
    },
};
spellEffect.Conditions.Add(CreateNeverApplyCondition());
spell.Effects.Add(spellEffect);
mod.Spells.Add(spell);

var writeParams = new BinaryWriteParameters
{
    ModKey = ModKeyOption.NoCheck,
    MastersListOrdering = MastersListOrderingOption.NoCheck,
};
mod.WriteToBinary(outputPath, writeParams);

// Round-trip verification: read back the generated ESP to prove it is valid Form 44 binary
using var verify = SkyrimMod.CreateFromBinaryOverlay(outputPath, SkyrimRelease.SkyrimSE);
if (verify.MagicEffects.Count != 1 || verify.Spells.Count != 1)
{
    throw new InvalidOperationException($"Verification failed: expected 1 MGEF and 1 SPEL, got {verify.MagicEffects.Count} and {verify.Spells.Count}.");
}

var verifyEffect = verify.MagicEffects.First();
var verifySpell = verify.Spells.First();
if (verifyEffect.FormKey.ID != 0x000800 || verifySpell.FormKey.ID != 0x000801)
{
    throw new InvalidOperationException($"Unexpected FormIDs: MGEF=0x{verifyEffect.FormKey.ID:X6}, SPEL=0x{verifySpell.FormKey.ID:X6}");
}
if (!verify.ModHeader.Flags.HasFlag(SkyrimModHeader.HeaderFlag.Small))
{
    throw new InvalidOperationException("Expected ESL Small Master flag to be set.");
}
if (verifySpell.EquipmentType.FormKey != eitherHandFormKey)
{
    throw new InvalidOperationException($"Unexpected EquipmentType FormKey: {verifySpell.EquipmentType.FormKey}");
}
if (verifyEffect.Conditions.Count != 1 || verifySpell.Effects.First().Conditions.Count != 1)
{
    throw new InvalidOperationException("Expected never-apply condition on both MGEF and SPEL effect.");
}

Console.WriteLine($"Successfully generated and verified {outputPath} ({new FileInfo(outputPath).Length} bytes)");
Console.WriteLine($"  MGEF: {verifyEffect.EditorID} (0x{verifyEffect.FormKey.ID:X6}), Conditions={verifyEffect.Conditions.Count}");
Console.WriteLine($"  SPEL: {verifySpell.EditorID} (0x{verifySpell.FormKey.ID:X6}) -> EitherHand ({verifySpell.EquipmentType.FormKey})");
