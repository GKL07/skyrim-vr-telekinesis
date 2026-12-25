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
mod.ModHeader.Description = "Dual-hand VR telekinesis spell with instant ragdoll, exact-bone grabbing, Force Crush, wrist twist pull/push, throwing, and physics impact damage.";
mod.ModHeader.Flags |= SkyrimModHeader.HeaderFlag.Small;

var effectFormKey = new FormKey(modKey, 0x000800);
var spellFormKey = new FormKey(modKey, 0x000801);
var eitherHandFormKey = new FormKey(skyrimEsm, 0x00013F44);

var mgef = new MagicEffect(effectFormKey, SkyrimRelease.SkyrimSE)
{
    EditorID = "DTVR_TelekinesisEffect",
    Name = "VR Telekinesis",
    Description = "Channel telekinetic force through this hand to grab, reel, slam, and throw NPCs, creatures, or objects.",
    Flags = MagicEffect.Flag.NoHitEvent
        | MagicEffect.Flag.NoHitEffect
        | MagicEffect.Flag.NoMagnitude
        | MagicEffect.Flag.NoArea
        | MagicEffect.Flag.Painless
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
mod.MagicEffects.Add(mgef);

var spell = new Spell(spellFormKey, SkyrimRelease.SkyrimSE)
{
    EditorID = "DTVR_TelekinesisSpell",
    Name = "Telekinesis (VR)",
    Description = "Hold Trigger to grab any NPC, creature, or physics object at the exact spot you aim at. Close that hand to crush every half second. Open it to stop crushing. Tilt palm up to pull closer or palm down to push farther; release while swinging to throw.",
    EquipmentType = eitherHandFormKey.ToNullableLink<IEquipTypeGetter>(),
    BaseCost = 1,
    Flags = SpellDataFlag.ManualCostCalc
        | SpellDataFlag.IgnoreResistance
        | SpellDataFlag.NoAbsorbOrReflect
        | SpellDataFlag.NoDualCastModification,
    Type = SpellType.Spell,
    ChargeTime = 0.0f,
    CastType = CastType.Concentration,
    TargetType = TargetType.TargetActor,
    CastDuration = 0.0f,
    Range = 1800.0f,
};
// Duration = 1 (without NoDuration or NoRecast) lets Skyrim's Concentration caster keep a single active effect
// alive instead of creating/destroying it every frame, while IgnoreResistance + NoAbsorbOrReflect prevent
// any "NPC resisted" HUD notifications.
var spellEffect = new Effect
{
    BaseEffect = mgef.ToNullableLink<IMagicEffectGetter>(),
    Data = new EffectData
    {
        Magnitude = 0.0f,
        Area = 0,
        Duration = 1,
    },
};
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
if (verifyEffect.Conditions.Count != 0 || verifySpell.Effects.First().Conditions.Count != 0)
{
    throw new InvalidOperationException("Expected zero conditions on MGEF and SPEL effect to prevent resist notifications.");
}

Console.WriteLine($"Successfully generated and verified {outputPath} ({new FileInfo(outputPath).Length} bytes)");
Console.WriteLine($"  MGEF: {verifyEffect.EditorID} (0x{verifyEffect.FormKey.ID:X6})");
Console.WriteLine($"  SPEL: {verifySpell.EditorID} (0x{verifySpell.FormKey.ID:X6}) -> EitherHand ({verifySpell.EquipmentType.FormKey})");
