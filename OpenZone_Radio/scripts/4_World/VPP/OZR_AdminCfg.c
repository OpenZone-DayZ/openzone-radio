// Профілі рацій в адмінській консолі ядра.
//
// ЧОМУ ПІД #ifdef AVPPAdminTools. Консоль -- служба ядра (транспорт, гейт прав і
// реєстр конфігів живуть там), а читає її вікно OpenZone у VPP. Тож реєстрація
// компілюється разом зі сторінкою рації в цьому вікні -- лише там, де завантажено
// VPP (з 2026-12-02 у самій рації; до того -- склейка OpenZone_Radio_VPP).
//
// Без VPP рація не втрачає нічого, крім живого редагування: профілі читаються з
// того ж файлу при старті, і правити його можна руками.
//
// Перевірка тут -- не дублікат клієнтської. Вкладка не дасть набрати дурницю,
// але аплікатор -- це межа: сюди приходить те, що надіслали, а не те, що
// показували. Клієнтові вірити не можна навіть адмінському.

#ifdef AVPPAdminTools

class OZR_ProfilesApplier : OZ_AdminCfgApplier
{
    override bool Apply(string json)
    {
        OZR_Profiles tmp;
        string err;
        if (!JsonFileLoader<OZR_Profiles>.LoadData(json, tmp, err) || !tmp)
        {
            OZR_Log.Warn("admin: RadioProfiles.json rejected: " + err);
            return false;
        }

        // КОПІЯ ОДРАЗУ ПІСЛЯ РОЗБОРУ, ПОКИ ЧИТАННЯ ЩЕ ЧЕСНЕ.
        //
        // tmp виділив рушій цілком -- і корінь, і кожен елемент масиву:
        // локал оголошено без new, тож жоден ініціалізатор поля не
        // виконувався, а розбір присвоїв лише те, для чого знайшов значення.
        // Правило -- не «в тому самому виклику», а ДО НАСТУПНОГО ВИДІЛЕННЯ, а
        // нижче заводиться array<string> і на кожному кроці склеюються рядки
        // попереджень. Тобто p.Problem() читав би вже зрушену купу -- і межа
        // довіри пропускала б або відкидала файл за чужими байтами.
        //
        // Порожній елемент шукаємо ДО копії: Copy() такі елементи викидає
        // (саме це робить OZR_Ether.Derive безпечним), а межа довіри мусить
        // ВІДМОВИТИ файлові, а не тихо стерти з нього рядок. Цей цикл нічого
        // не виділяє, поки не знайшов порожній, -- а знайшовши, виходить.
        if (tmp.Radios)
        {
            for (int e = 0; e < tmp.Radios.Count(); e++)
            {
                if (tmp.Radios[e])
                    continue;

                OZR_Log.Warn("admin: RadioProfiles.json rejected: entry " + e.ToString() + " is empty");
                return false;
            }
        }
        tmp = tmp.Copy();

        // ТОЙ САМИЙ ПРЕДИКАТ, ЩО Й СКРІЗЬ -- OZR_RadioProfile.Problem.
        //
        // Тут стояв власний, третій за рахунком набір перевірок, і він уже
        // розійшовся із сусідніми: про MinMHz <= 0 він не питав. Профіль із
        // нулем приймався, лягав на диск -- і на наступному завантаженні
        // OZR_Profiles.Validate тихо його викидав, а OZR_Ether.Derive і зовсім
        // відмовлявся вивести ефір. Адмін бачив «збережено», хоч правки не
        // сталося. Аплікатор -- це межа: сюди приходить надіслане, а не
        // показане, і вірити клієнтові не можна навіть адмінському.
        //
        // ВІДМОВЛЯЄМО ЦІЛКОМ, а не пропускаємо поганий рядок: адмін мусить
        // побачити відмову, а не тихо втратити один профіль із набору.
        //
        // Перевірки на порожній масив тут більше немає: Copy() заводить його
        // сам, тож після копії Radios є завжди, хай і порожній.
        //
        // Без ref: масив-локал і так володіє тим, що тримає, а `ref` на
        // локалі -- зміряна пастка (сервер падав у чужій функції).
        array<string> seen = new array<string>();

        for (int i = 0; i < tmp.Radios.Count(); i++)
        {
            OZR_RadioProfile p = tmp.Radios[i];

            string bad = p.Problem();
            if (bad != "")
            {
                OZR_Log.Warn("admin: RadioProfiles.json rejected: " + p.Named() + " " + bad);
                return false;
            }

            // Два профілі на один клас -- це не помилка формату, а питання
            // без відповіді: OZR_Profiles.For віддає перший, і другий не
            // робить нічого мовчки.
            if (seen.Find(p.ClassName) >= 0)
            {
                OZR_Log.Warn("admin: RadioProfiles.json rejected: " + p.ClassName + " is listed twice");
                return false;
            }
            seen.Insert(p.ClassName);
        }

        OZR_ConfigLoader<OZR_Profiles>.Save(OZR_Const.PROFILES, "RadioProfiles", tmp);
        OZR_Profiles.ServerLoad();

        // Ефір іде слідом за профілями, завжди. Інакше на диску лишилась би
        // сітка, виведена з ПОПЕРЕДНІХ чисел.
        OZR_EtherServer.Publish(OZR_Profiles.Get());

        // І доїжджає до тих, хто вже в грі. Пакет синхронізації ядра клієнт
        // отримує на вході й далі не питає, тож без цього рядка кейпад і PTT
        // у онлайну лишались би зі старими смугами до перезаходу -- при тому,
        // що сервер уже рахує по нових.
        OZR_EtherServer.Broadcast();
        return true;
    }
}

// Власні налаштування рації (OZ_Radio_Settings.json): перемикачі бункерного шипу й
// журналу налагодження на сторінці рації і сирий текст на Ядро › Файли конфігів.
class OZR_SettingsApplier : OZ_AdminCfgApplier
{
    override bool Apply(string json)
    {
        // Корінь створює СКРИПТ (new): ключ, якого в тексті немає, лишає
        // ініціалізатор поля, а не нуль (шапка OZR_Settings). Тож текст без
        // BunkerStatic -- це вимкнений шип, як і на старті.
        OZR_Settings tmp = new OZR_Settings();
        string err;
        if (!JsonFileLoader<OZR_Settings>.LoadData(json, tmp, err))
        {
            OZR_Log.Warn("admin: RadioSettings rejected: " + err);
            return false;
        }

        // Версія -- поточна: інакше наступний старт «мігрував» би щойно
        // записаний файл і переписав би його ще раз.
        tmp.Version = tmp.LatestVersion();
        OZR_ConfigLoader<OZR_Settings>.Save(OZR_Const.SETTINGS, "Radio", tmp);

        // Перечитати так само, як старт і «Перечитати всі модулі»
        // (OZR_Facts.Reload): одна дорога від файлу до живих налаштувань.
        OZR_Settings.ServerLoad();
#ifdef OpenZone_Radio_PDA
        // Один вимикач діагностики на родину: зі склейкою КПК рівень задає ядро.
        OZR_Log.SetDebug(OZ_Log.IsDebug());
#endif

        // Пакет ядра клієнт отримує на вході й далі не питає: без розсилки
        // нове значення дійшло б до онлайну лише після перезаходу.
        OZR_EtherServer.Broadcast();

        // The debug log is named by its LIVE level, not by the file's field: with the
        // PDA glue the two differ (the lines above), and the line has to say what the
        // logs will show.
        OZR_Settings st = OZR_Settings.Get();
        if (st)
        {
            string said = "admin: radio settings applied, bunker static = " + st.BunkerStatic.ToString();
            said += ", debug log = " + OZR_Log.IsDebug().ToString();
            OZR_Log.Info(said);
        }
        return true;
    }
}

#endif
