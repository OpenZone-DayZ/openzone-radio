// Серверна половина VPP-субмода: одна реєстрація й нічого більше.
//
// Модуль потрібен рівно тому, що реєструвати конфіг у консолі ядра треба на
// СЕРВЕРІ й після того, як рація свої профілі прочитала. Вкладка на клієнті
// про це не знає й знати не мусить: вона лише просить конфіг на ім'я.

#ifdef AVPPAdminTools

[CF_RegisterModule(OZR_VppModule)]
class OZR_VppModule : CF_ModuleWorld
{
    // Ім'я конфіга в консолі ядра. Живе тут, бо тут його й реєструють; окремий
    // клас на одну константу й один рядок Declare() був зайвою ланкою.
    static const string CFG_PROFILES = "RadioProfiles";
    // Власні налаштування рації (OZ_Radio_Settings.json). Сторінка править у
    // ньому одне поле -- бункерний шип; решту можна правити сирим текстом на
    // Ядро › Файли конфігів.
    static const string CFG_SETTINGS = "RadioSettings";

    override void OnInit()
    {
        super.OnInit();
        EnableMissionStart();
    }

    override void OnMissionStart(Class sender, CF_EventArgs args)
    {
        super.OnMissionStart(sender, args);

        if (!GetGame().IsServer())
            return;

        OZ_AdminCfg.Register(CFG_PROFILES, OZR_Const.PROFILES, new OZR_ProfilesApplier(), "radio");
        OZ_AdminCfg.Register(CFG_SETTINGS, OZR_Const.SETTINGS, new OZR_SettingsApplier(), "radio");
    }
}

#endif
