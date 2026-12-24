// Профіль вступає в дію тут -- у ванільному кроці настройки. І тут же живе
// синхронізація частоти, без якої клієнт її просто не бачить.
//
// Обидві ванільні дії, в руках і на землі, сходяться в TransmitterBase.
// SetNextFrequency, і обидві -- у OnFinishProgressServer, тобто на СЕРВЕРІ.
// Це один вузол на всю гру, і саме тому обмеження живе тут, а не в двох діях і
// не в сторінці КПК: рацію крутять дією, а не вкладкою.
//
// ЧОМУ ІНДЕКС ДОВОДИТЬСЯ ВОЗИТИ САМИМ. Рушій тримає налаштований індекс у
// власному нативному стані предмета, а не в скриптовій змінній. SetSynchDirty
// будить синхронізацію СКРИПТОВИХ змінних -- і до рушійного поля не має
// стосунку. Через це на клієнті лишалося старе число, доки предмет не
// синхронізувався з якоїсь іншої причини: увімкнули-вимкнули рацію -- і
// підпис «стрибав». Тому ми заводимо власну синхрозмінну й кладемо індекс у
// неї щоразу, коли він змінився.
//
// Рація без профілю лишається ванільною в частині КРОКУ, але індекс возить
// однаково: підпис має бути правдивим у будь-якої рації.

// ДЕ РІЧ ЛЕЖИТЬ ВІДНОСНО ЛЮДИНИ -- одним числом, для всіх, хто питає.
//
// 3 руки, 2 ланцюжок причеплень до персонажа, 1 десь у карго при ньому,
// 0 не при людині взагалі: земля, ящик, транспорт, чужий склад.
//
// ЦЕ ПРАВИЛО ГАШЕТКИ, І ТІЛЬКИ ЇЇ (ТЗ-4 E1). Ланцюжок відповідає рівно на
// одне питання: ЯКА з принесених рацій відкриє ефір, коли гравець тисне
// клавішу. Інших рішень на ньому більше не стоїть.
//
// ПРИЙОМ СЮДИ БІЛЬШЕ НЕ ЗАГЛЯДАЄ -- рішення власника 2026-09-07 (ТЗ-4 §E2)
// скасувало R-E2.1: рація приймає скрізь, де вона під живленням, -- і ручна,
// і плата в КПК, хоч на дні рюкзака. Разом із вимогою пішов її єдиний тутешній
// споживач, AtHand() («ранг >= 2»): лишити мертве правило поруч із живим
// означало б лишити наступному читачеві вибір, яким із двох міряти. Тепер
// вибору немає -- ланцюжок один, і він про гашетку.
//
// ОКРЕМИМ ДОМОМ, а не методом рації, і ця причина не змінилась: питає не сама
// лише рація. Плата в КПК -- attachment приладу, тож її місце -- це місце
// ПРИЛАДА, а прилад передавачем не є. Цією ж функцією підписується рядок
// діагностики прийому -- там вона показує МІСЦЕ й нічого не вирішує.
class OZR_Reach
{
    // Вісім ланок -- стеля з ТЗ-4 R-E1.8: цикл у батьках не має вішати кадр.
    // Реальний ланцюжок -- три-чотири (плата -> КПК -> розвантаження ->
    // гравець), тож вісім не обмежують нікого чесного.
    private static const int HOPS_MAX = 8;

    // ЛАНЦЮЖОК ДО ПЕРСОНАЖА, а не одне місце (ТЗ-4 R-E1.5, R-E1.8).
    //
    // Перша версія питала лише, ЧИМ прицеплена сама рація. Цього мало:
    // рація на слоті розвантаження, яке лежить у рюкзаку, і плата в КПК,
    // що лежить у рюкзаку, обидві відповідали «ATTACHMENT» і говорили --
    // а мусять мовчати, бо вище них є ланка «в карго». Тому піднімаємось
    // по батьках до персонажа й дивимось на КОЖНУ ланку.
    //
    // Ранг -- найгірша ланка на шляху: руки самої речі дають 3; далі
    // будь-яке ATTACHMENT/HANDS не псує, а перше ж CARGO опускає до 1.
    static int RankOf(EntityAI it)
    {
        if (!it)
            return 0;

        if (!it.GetInventory())
            return 0;

        InventoryLocation loc = new InventoryLocation;
        if (!it.GetInventory().GetCurrentInventoryLocation(loc))
            return 0;

        int first = loc.GetType();
        if (first == InventoryLocationType.HANDS)
            return 3;

        int rank = 0;
        if (first == InventoryLocationType.ATTACHMENT)
            rank = 2;
        else if (first == InventoryLocationType.CARGO)
            rank = 1;
        else
            return 0;

        EntityAI parent = loc.GetParent();
        int hops = 0;

        while (parent && hops < HOPS_MAX)
        {
            // Дійшли до персонажа -- ланцюжок зійшовся.
            if (Man.Cast(parent))
                break;

            if (!parent.GetInventory())
                return 0;

            InventoryLocation up = new InventoryLocation;
            if (!parent.GetInventory().GetCurrentInventoryLocation(up))
                return 0;

            int kind = up.GetType();

            if (kind == InventoryLocationType.CARGO || kind == InventoryLocationType.PROXYCARGO)
                rank = 1;
            else if (kind != InventoryLocationType.ATTACHMENT && kind != InventoryLocationType.HANDS)
                return 0;

            parent = up.GetParent();
            hops++;
        }

        // Ланцюжок не дійшов до людини: земля, ящик, транспорт, або вісім
        // ланок -- усе це «не при тобі».
        if (!parent || !Man.Cast(parent))
            return 0;

        return rank;
    }
}

modded class TransmitterBase
{
    // -1 -- «сервер ще нічого не сказав». Нуль не годиться: нульовий індекс --
    // це справжній канал, і сплутати «канал 0» з «невідомо» не можна.
    private int m_OZR_Index = -1;

    // Чи відкритий ефір ЗАРАЗ. Поле СЕРВЕРНЕ, і синхронізації в ньому більше
    // немає: клієнтові їде лічильник країв (нижче), а не стан.
    private bool m_OZR_Air = false;

    // СКІЛЬКИ РАЗІВ ЕФІР ПЕРЕМИКАВСЯ -- ось що їде клієнтові замість стану.
    //
    // Стан не годився, і це почув власник 2026-09-09: клацання грали «не
    // завжди». Синхронізація возить ЗНАЧЕННЯ на момент відправки, а не кожну
    // зміну. Натиснути й відпустити швидше за один інтервал синхронізації --
    // і біт, перевернувшись двічі, приїжджав тим самим; клієнт бачив
    // «нічого не змінилось» і мовчав про ОБИДВА краї.
    //
    // Лічильник цього не вміє: він лише росте, тож клієнт бачить, СКІЛЬКИ
    // країв пройшло повз нього, і догравляє їх у порядку.
    //
    // НАПРЯМ -- ЦЕ ПАРНІСТЬ, окремого біта не треба й не можна. Нуль означає
    // закритий ефір, а OZR_PublishAir рахує лише СПРАВЖНІ зміни -- отже
    // непарний номер краю це завжди «відкрито», парний -- «закрито». Другий
    // синхробіт поруч міг би приїхати не разом із лічильником, і тоді напрям
    // сплеску брехав би.
    //
    // Без меж -- з тієї ж причини, що й індекс вище: два аргументи в
    // RegisterNetSyncVariableInt -- це квантування, а не перевірка.
    private int m_OZR_AirSeq = 0;

    // Чим саме він відкритий: утриманням клавіші чи защіпкою.
    //
    // Різниця не косметична. Кинута рація з УТРИМАННЯМ мусить замовкнути --
    // край відпускання по неї вже не прийде. Кинута рація із ЗАЩІПКОЮ мусить
    // говорити далі: замок ставлять навмисне, і підкинута відкрита рація --
    // це інструмент, а не недогляд (рішення власника 2026-09-02).
    private bool m_OZR_Latched = false;

    // Який край клієнт уже відіграв. Не стан, а НОМЕР: порівнюються номери, і
    // різниця між ними -- це рівно ті клацання, які він ще винен.
    private int m_OZR_SeqHeard = 0;

    // Чи клієнт бачив хоч одну синхронізацію цієї рації.
    //
    // ПЕРША -- НІМА, і це не заощадження. Рація, яка в'їхала в твій пузир,
    // коли в неї вже говорять, при тобі не відкривалась: сплеск відкриття на
    // неї був би звуком події, якої ти не заскочив. Так само й своя рація на
    // вході в гру -- вона не «щойно відкрилась», вона просто така приїхала.
    // Тому перший номер лише запам'ятовується.
    private bool m_OZR_Seeded = false;

    // Коли рація востаннє була в руках. Час рушія, серверний бік.
    //
    // Нуль означає «за цю сесію не тримали». Це не те саме, що «не носять»:
    // після рестарту сервера пам'ять порожня в усіх, і PTT не має через це
    // замовкнути -- див. OZR_Module.OZR_SetAll.
    private int m_OZR_HeldAt = 0;

    // Не ref: EffectSound належить SEffectManager, і ваніль тримає свій
    // m_SoundLoop так само (transmitterbase.c:7).
    //
    // РУКАВІВ ДВА, а не один, і це вимога від пари країв в одному кадрі.
    // Object.PlaySoundSet зупиняє незациклений звук, який ще грає у ТОМУ
    // САМОМУ рукаві (object.c:1249). Поки клацання приходили поодинці, це
    // було доречно: закриття обриває відкриття. Але догране в одному кадрі
    // клацання гашетки в спільному рукаві обірвало б саме себе -- і з двох
    // сплесків лишився б один.
    private EffectSound m_OZR_SquelchOpen;
    private EffectSound m_OZR_SquelchShut;

    void TransmitterBase()
    {
        // БЕЗ МЕЖ, і це навмисна відмова від попереднього рішення.
        //
        // Було: RegisterNetSyncVariableInt("m_OZR_Index", -1, INDEX_MAX), де
        // INDEX_MAX = 65535. Задум був чесний -- прив'язати ширину синхронізації
        // до стелі ефіру, щоб сітка не могла стати ширшою за те, що доїде до
        // власника рації. Ціна виявилась іншою, ніж здавалось.
        //
        // Два аргументи -- це КВАНТУВАННЯ: рушій рахує з діапазону кількість
        // біт. Діапазон -1..65535 -- це 65537 значень, тобто СІМНАДЦЯТЬ біт,
        // на один більше за слово. Ваніль такого не робить ніде: найширше, що
        // в неї є, -- 0..9999 у кодовому замку, решта це десятки й сотні, а
        // там, де діапазон не малий (хеші, m_GateState, m_SyncParts01), вона
        // бере саме цю форму -- без меж, повним int.
        //
        // Прив'язку до стелі ефіру це не втрачає, а робить непотрібною: повний
        // int возить будь-яке ділення, яке взагалі може існувати.
        RegisterNetSyncVariableInt("m_OZR_Index");

        // Ефір їде своїм числом, і возити його доводиться з тієї ж причини,
        // що й індекс: EnableBroadcast -- рушійний стан, і SetSynchDirty про
        // нього нічого не знає. Без цього числа squelch чув би лише той, хто
        // натиснув, бо звук грає КЛІЄНТ, а рішення приймає сервер.
        //
        // Реєструється в конструкторі МОДОВАНОГО TransmitterBase, тобто в
        // усіх передавачів гри -- і в ручної рації, і в плати КПК
        // (OZ_Module_Radio extends TransmitterBase), і в ванільної
        // PersonalRadio. Одне місце, жодного класу поза ним.
        RegisterNetSyncVariableInt("m_OZR_AirSeq");
    }

    // Гучний «бункерний» шип -- лише з дозволу сервера і лише на справжніх
    // 80,000 МГц.
    //
    // Ваніль вмикає його, коли КЛІЄНТ вважає рацію налаштованою на 80,0 МГц, а
    // частоту клієнт рахує сам -- з власної таблиці з дев'яти значень за
    // індексом mod 9. На нашій сітці (136,000 + 0,05 * i) це кожен дев'ятий
    // канал, зокрема заводський 136,000: шип у п'ять разів гучніший за звичайний
    // і чутний утричі далі, тож його чують усі навколо. Прокси частот стоїть
    // лише на сервері і клієнтової таблиці не міняє.
    //
    // Тому три правила, по черзі:
    //   1. сервер не сказав «увімкнено» -- шипу немає. Це і вимкнений
    //      OZR_Settings.BunkerStatic (умовчання), і вікно після входу, поки
    //      пакет ядра ще не приїхав: тоді сітки ще немає, і без цього правила
    //      клієнт пішов би ванільним шляхом за своєю таблицею;
    //   2. клієнт має нашу сітку -- частоту рахуємо самі, з присланого індексу,
    //      і порівнюємо з 80,000 (OZR_Const.BUNKER_MHZ);
    //   3. сітки немає (сервер на ванільних частотах) -- як у ванілі.
    //
    // Рація, що вже звучить, переглядає вибір лише на своїй наступній
    // синхронізації (ванільний OnVariablesSynchronized: вимкнути-увімкнути,
    // перестроїти, гашетка), а не в мить, коли адмін перемкнув налаштування.
    override protected bool UseBunkerStaticNoise()
    {
        if (!OZR_Audio.BunkerStatic())
            return false;

        if (OZR_ClientGrid.Ready())
        {
            // Лише присланий індекс: рушійний на клієнті рахує ванільна
            // таблиця, тобто саме та неправда, від якої тут тікаємо.
            if (m_OZR_Index < 0 || SOUND_BUNKER_STATIC_NOISE == "")
                return false;

            float mhz = OZR_ClientGrid.MHzAt(m_OZR_Index);
            return Math.AbsFloat(mhz - OZR_Const.BUNKER_MHZ) <= OZR_Const.BUNKER_MHZ_EPS;
        }

        return super.UseBunkerStaticNoise();
    }

    // Єдине місце, де частота міняється. Все інше кличе саме його, щоб не
    // лишилось шляху, який змінює індекс і забуває про це сказати.
    void OZR_TuneTo(int index)
    {
        SetFrequencyByIndex(index);
        OZR_Publish();
    }

    void OZR_Publish()
    {
        if (!GetGame() || !GetGame().IsServer())
            return;

        m_OZR_Index = GetTunedFrequencyIndex();
        SetSynchDirty();
    }

    // Індекс, якому можна вірити на обох боках. На сервері істина -- рушій;
    // на клієнті -- те, що прислали, і лише поки не прислали, доводиться
    // питати рушій (він там відповість по СВОЇЙ ванільній таблиці, тобто
    // майже напевно неправду -- але це краще за порожнечу).
    int OZR_ShownIndex()
    {
        if (GetGame() && GetGame().IsServer())
            return GetTunedFrequencyIndex();

        if (m_OZR_Index >= 0)
            return m_OZR_Index;

        return GetTunedFrequencyIndex();
    }

    // Чи рація ЖИВА -- увімкнена й живиться. Вимкнена рація не крутиться:
    // ручка на мертвій коробці не має що зрушити, і показувати клавіатуру для
    // неї теж нема сенсу.
    //
    // Питаємо енергоменеджер, а не IsReceiving: приймання вмикається у
    // OnWorkStart, тобто вже НАСЛІДОК живлення, і на клієнті воно може
    // відставати. IsWorking -- це саме «увімкнена й має чим працювати».
    bool OZR_IsPowered()
    {
        ComponentEnergyManager em = GetCompEM();
        if (em)
            return em.IsWorking();

        return IsReceiving() || IsBroadcasting();
    }

    // Наступне ділення в межах відрізка, з обгортанням по КОЛУ ВІДРІЗКА.
    // Обгортання, а не упор: ванільна поведінка -- це цикл, і рація, яка
    // дійшла до краю й перестала крутитись, читалась би як зламана.
    //
    // Межі беруться з OZR_Grid.Window -- тобто вже перетнуті з тим, що рушій
    // роздає ЗАРАЗ. Профіль може випереджати ефір (його щойно правили, а
    // сервер ще не перезапускали), і тоді рація крутиться по спільній частині.
    private int OZR_NextIndex(OZR_RadioProfile p, int current)
    {
        int lo;
        int hi;
        int stride;
        if (!OZR_Grid.Window(p, lo, hi, stride))
            return GetTunedFrequencyIndex();

        if (current < lo || current > hi)
            return lo;

        // Прив'язуємось до ґратки САМОГО профілю, а не до сітки рушія: рація
        // могла стояти між своїми діленнями, якщо профіль щойно змінили.
        int next = OZR_Chan.Snap(current, lo, hi, stride) + stride;
        if (next > hi)
            next = lo;
        return next;
    }

    override void SetNextFrequency(PlayerBase player = NULL)
    {
        // Вимкнену рацію не крутимо взагалі -- ні нашу, ні ванільну.
        if (!OZR_IsPowered())
            return;

        OZR_Meter.Hit(OZR_Meter.KNOB);

        OZR_RadioProfile p = OZR_Profiles.For(GetType());

        // Не наша рація, або сітка не годиться для профілів (непропатчений
        // сервер) -- крок хай буде ванільний, але сказати про нього все одно
        // треба.
        if (!p || !OZR_Grid.Ready())
        {
            super.SetNextFrequency(player);
            OZR_Publish();
            return;
        }

        OZR_TuneTo(OZR_NextIndex(p, GetTunedFrequencyIndex()));
    }

    // Свіжа рація прокидається на нулі сітки, а нуль лежить поза відрізком
    // майже кожного профілю. Гравець узяв би її в руки й побачив частоту, на
    // якій його рація фізично не працює -- тож заводимо її одразу в свою смугу.
    override void EEInit()
    {
        super.EEInit();

        if (!GetGame() || !GetGame().IsServer())
            return;

        // Міряється з кінця в кінець для дебаг-режиму лагів; тіло незмінне.
        // Саме цей шлях коштував 1.8 мс на рацію до 2026-09-06, і саме тут
        // лічильник каже, скільки раз на хвилину він біжить на живому сервері.
        int mt = OZR_Meter.Begin();
        OZR_InitBand();
        OZR_Meter.End(OZR_Meter.EEINIT, mt);
    }

    private void OZR_InitBand()
    {
        OZR_RadioProfile p = OZR_Profiles.For(GetType());
        int lo;
        int hi;
        int stride;
        if (!p || !OZR_Grid.Window(p, lo, hi, stride))
        {
            OZR_Publish();
            return;
        }

        int cur = GetTunedFrequencyIndex();
        if (cur < lo || cur > hi)
            OZR_TuneTo(lo);
        else
            OZR_Publish();
    }

    // Рація потрапила в руки -- запам'ятовуємо КОЛИ.
    //
    // Гравець носить кілька рацій, а говорить в одну: ту, яку діставав. Місце
    // саме по собі цього не каже -- дві рації на двох слотах виглядають
    // однаково, -- тому потрібен час, а не лише розташування.
    override void EEItemLocationChanged(notnull InventoryLocation oldLoc, notnull InventoryLocation newLoc)
    {
        super.EEItemLocationChanged(oldLoc, newLoc);

        if (!GetGame() || !GetGame().IsServer())
            return;

        if (newLoc.GetType() == InventoryLocationType.HANDS)
            m_OZR_HeldAt = GetGame().GetTime();

        // Рація змінила місце з відкритим ефіром -- закриваємо, якщо його
        // тримала КЛАВІША, і лишаємо, якщо замок.
        //
        // Чому це взагалі тут. Край відпускання обходить інвентар ГРАВЦЯ, а
        // рації, яку щойно кинули, там уже немає -- отже закрити її нема кому,
        // і вона лишалась би відкритою на землі назавжди, транслюючи все, що
        // скажуть поруч. Відкритий мікрофон, якого ніхто не вимкне. Саме від
        // цього PTT і заводили, тож дірка була в найгіршому місці.
        //
        // Із замком це, навпаки, робоча поведінка: підкинути відкриту рацію --
        // намір, а не помилка.
        if (m_OZR_Air && !m_OZR_Latched)
        {
            EnableBroadcast(false);
            OZR_PublishAir(false);
            if (OZR_Log.IsDebug())
                OZR_Log.Dbg("ptt gate: " + GetType() + " left its place with the air open on a held key - shut");
        }
    }

    int OZR_HeldAt()
    {
        return m_OZR_HeldAt;
    }

    // WHAT THE SERVER THINKS OF THIS SET'S AIR -- readable on both sides
    // (2026-12-20).
    //
    // On the server it is the field. On a client it is the PARITY of the synced
    // edge counter: the counter grows only on a real edge and starts shut, so an
    // odd number is always "open" (see m_OZR_AirSeq). Nothing new rides the
    // wire for this -- the number already travels for the squelch.
    //
    // This is the answer half of the key's dialogue. The client opens its own
    // copy of the broadcast flag at once and used to take the rest on faith;
    // the engine flag on a client says what the CLIENT did, and only this
    // number says what the server did (OZR_Ptt.Insist).
    //
    // It lags by a ping and a sync interval, so whoever asks has to wait that
    // long before calling a silence a refusal.
    bool OZR_AirOpen()
    {
        if (GetGame() && GetGame().IsServer())
            return m_OZR_Air;

        return (m_OZR_AirSeq % 2) == 1;
    }

    // Open on a HELD key rather than on the latch. Server side only: the latch
    // is not synced, and a client asking would always hear "held".
    bool OZR_AirHeld()
    {
        if (!m_OZR_Air)
            return false;

        return !m_OZR_Latched;
    }

    // Наскільки ця рація «на видноті» -- більше значить ближче до рук.
    //
    // Одне місце на обидва боки: сервер вирішує, кого відкрити, а клієнт
    // малює іконку, і розходження між ними -- це кнопка, яка світиться й
    // нічого не робить.
    //
    // 3 руки, 2 слот, 1 карго, 0 не тут. Карго повертає нуль, коли сервер
    // його не дозволив: тоді рація в рюкзаку не існує для гашетки взагалі.
    int OZR_SpeakRank(bool cargoAllowed)
    {
        // Знеструмлена рація -- не кандидат, і це правило СПІЛЬНЕ для обох
        // сторін, тому живе тут, а не в тому, хто питає.
        //
        // Зміряно 2026-09-02: вимкнена рація в руках вигравала за місцем
        // (ранг 3), OZR_SetSpeaking їй відмовляв, а клієнт, який мертві
        // коробки й так пропускав, знаходив увімкнену на слоті й засвічував
        // ON AIR. У підсумку індикатор горів, а ефір мовчав -- і в лозі
        // стояло "opens 1", бо рахували вибраних, а не відкритих.
        if (!OZR_IsPowered())
            return 0;

        // МІСЦЕ рахує OZR_Reach (ТЗ-4 R-E1.5, R-E1.8) -- і це єдине рішення,
        // яке на ланцюжку лишилось. Прийом на нього більше не спирається:
        // рішення власника 2026-09-07 зняло R-E2.1, і слухає рація скрізь, де
        // під живленням.
        int rank = OZR_Reach.RankOf(this);

        // Карго повертає нуль, коли сервер його не дозволив: тоді рація в
        // рюкзаку не існує для гашетки взагалі.
        if (rank == 1 && !cargoAllowed)
            return 0;

        return rank;
    }

    // Предмет щойно підняли зі збереження -- рушій уже поставив збережений
    // індекс, і про нього теж треба сказати, інакше після рестарту клієнт
    // побачив би не ту частоту, на якій рація насправді стоїть.
    override bool OnStoreLoad(ParamsReadContext ctx, int version)
    {
        if (!super.OnStoreLoad(ctx, version))
            return false;

        OZR_Meter.Hit(OZR_Meter.STORE);

        // ЩО САМЕ ПОВЕРНУВ РУШІЙ -- одним рядком, і цей рядок помирив два
        // документи, які казали різне.
        //
        // Функціональна спека (§3.6) обіцяла рацію, яка повертається
        // ВИМКНЕНОЮ; замір плати 2026-09-06 (OZR_Board.OnStoreLoad) показав,
        // що біт вимикача рушій зберігає. Обидва мали рацію -- про РІЗНІ
        // випадки, і різниця не в класі речі, а в тому, ЧИЯ вона в мить
        // збереження.
        //
        // ЗМІРЯНО 2026-09-07, повний набір, три рестарти поспіль:
        //
        //   ручна рація В СВІТІ (лежить, з батареєю, ввімкнена)
        //       -> on=true  receiving=true  (OZ_Radio_50m, index 4720; одразу
        //          по ній «ptt gate: powered up» -- рушій справді її завів)
        //   та сама рація В РУКАХ гравця, ввімкнена перед виходом
        //       -> on=false receiving=true  (той самий клас, той самий індекс)
        //   плата в КПК гравця, ввімкнена перед виходом
        //       -> on=true  receiving=true  (OZ_Module_Radio, index 4160)
        //
        // Пояснення, яке ці три рядки складають: вимикач гасне не при
        // збереженні, а при РОЗБИРАННІ ПЕРСОНАЖА. Ручна рація має власний
        // EnergyManager, і теардаун виходу його зупиняє -- у файл їде вже
        // вимкнена. Плата свого живлення не має взагалі: її вимикач крутить
        // мод (OZR_Wake), теардаун про нього не знає, і біт лишається як був.
        // Рація в світі персонажа не має, розбирати нема чого.
        //
        // ІНДЕКС І ПРИЙОМ переживають рестарт ЗАВЖДИ -- у всіх трьох рядках і
        // в кожній іншій рації того ж лога.
        //
        // Рядок складається ПІСЛЯ перевірки прапорця (D225).
        if (OZR_Log.IsDebug())
        {
            string woke = "radio restored: " + GetType();
            woke += " on=" + IsOn().ToString();
            woke += " receiving=" + IsReceiving().ToString();
            woke += " index=" + GetTunedFrequencyIndex().ToString();
            OZR_Log.Dbg(woke);
        }

        // Збережений індекс міг пережити сітку, в якій він щось означав.
        //
        // Ефір виводиться з профілів, тож після їх правки й рестарту сітка
        // буває іншою: рація прокидається за межами власної смуги, мовчить, а
        // ванільна ручка від смуги тільки віддаляє -- ваніль крокує +1 і про
        // смуги не знає. EEInit це вміє, але відпрацьовує ДО
        // super.OnStoreLoad, тобто до того, як збережений індекс поставили;
        // для піднятого зі збереження предмета з нього користі немає.
        //
        // Коли сітки нема взагалі, чіпати нічого: рушій візьме
        // table[index & 7], і це справжній ванільний канал.
        OZR_RadioProfile p = OZR_Profiles.For(GetType());
        int lo;
        int hi;
        int stride;
        if (p && OZR_Grid.Window(p, lo, hi, stride))
        {
            int cur = GetTunedFrequencyIndex();
            if (cur < lo || cur > hi)
            {
                string said = GetType() + " woke up on index " + cur.ToString();
                said += ", outside its band " + lo.ToString() + ".." + hi.ToString();
                said += " - brought back to " + lo.ToString();
                OZR_Log.Info(said);

                // OZR_TuneTo сам розкаже клієнтові -- окремий OZR_Publish тут
                // був би другим повідомленням про ту саму зміну.
                OZR_TuneTo(lo);
                return true;
            }
        }

        OZR_Publish();
        return true;
    }

    // --------------------------------------------------------------- PTT
    //
    // Ваніль відкриває передавач разом із живленням: OnWorkStart кличе
    // EnableBroadcast(true), і далі увімкнена рація везе голос власника
    // завжди -- хоч із рюкзака. Для рації з кнопкою «говорити» це рівно
    // навпаки, тож ефір доводиться ЗАКРИВАТИ одразу після ванільного кроку.
    //
    // Тільки для ПРОФІЛЬНИХ рацій. Ванільна PersonalRadio і чужі передавачі
    // лишаються ванільними: міняти поведінку предметів, яких цей мод не
    // робив, значить ламати їх для модів, які на неї розраховують.
    override void OnWorkStart()
    {
        super.OnWorkStart();

        if (!GetGame() || !GetGame().IsServer())
            return;

        OZR_Meter.Hit(OZR_Meter.WORK_ON);

        if (OZR_Profiles.For(GetType()))
        {
            EnableBroadcast(false);
            OZR_PublishAir(false);

            // Видно в лозі стенда. Інакше «ефір закритий» -- твердження без
            // жодного спостережуваного наслідку: рація, яка мовчить, і рація,
            // якої гейт не торкнувся, зовні виглядають однаково доти, доки
            // хтось не спробує в неї заговорити.
            if (OZR_Log.IsDebug())
                OZR_Log.Dbg("ptt gate: " + GetType() + " powered up with the air shut");
        }
    }

    // ЖИВЛЕННЯ ЗНИКЛО -- ефір закриваємо ТИМ САМИМ шляхом, що й клавішею.
    //
    // Ваніль тут кличе EnableBroadcast(false) і про наш стан не знає нічого
    // (transmitterbase.c:109). Через це рація, у якої сіла батарея з
    // відкритим ефіром, лишалась «відкритою» для OZR_PublishAir НАЗАВЖДИ:
    // рушій мовчав, m_OZR_Air стояв true, -- і наступне натискання гашетки
    // виходило на рівності, тобто не давало краю ЗОВСІМ. Клацання відкриття
    // по цій рації не грало більше ніколи, і жодного сліду цьому не було.
    //
    // Замок знімаємо тут же: він тримає ефір відкритим після відпускання
    // клавіші, і пережити знеструмлення він не має права -- інакше рація,
    // якій повернули батарею, заговорила б сама.
    //
    // Плати це не стосується: OZ_Module_Radio перекриває OnWorkStop порожнім
    // тілом і super не кличе -- живлення в неї не своє, а приладу.
    override void OnWorkStop()
    {
        super.OnWorkStop();

        if (!GetGame() || !GetGame().IsServer())
            return;

        OZR_Meter.Hit(OZR_Meter.WORK_OFF);

        OZR_PublishAir(false);
        m_OZR_Latched = false;
    }

    // Клієнт сказав, що гравець тримає (або защіпнув) кнопку.
    //
    // Перевірка живлення тут не зайва, хоч клієнт її вже робив: вимкнути
    // рацію можна між пакетом і його обробкою, а відкритий передавач на
    // знеструмленій коробці -- це стан, якого не буває.
    // Повертає, чи ефір справді перемкнувся: відмова знеструмленій рації --
    // це "false", і лічильник у OZR_SetAll рахує саме це, а не сам вибір.
    bool OZR_SetSpeaking(bool on, bool locked)
    {
        OZR_Meter.Hit(OZR_Meter.SPEAK);

        if (!OZR_IsPowered())
        {
            EnableBroadcast(false);
            OZR_PublishAir(false);
            m_OZR_Latched = false;
            // The closing pass walks every profiled set, so this line is
            // written for a dead set on RELEASE too; say which edge it was.
            if (OZR_Log.IsDebug())
            {
                string edge = "shut";
                if (on)
                    edge = "open";
                OZR_Log.Dbg("ptt gate: " + GetType() + " is dead - asked to " + edge + ", air kept shut");
            }
            return false;
        }

        // ГІЛКОЮ, А НЕ ЛАНЦЮЖКОМ. Складене «&&», покладене прямо в поле
        // об'єкта на купі, у цьому рушії або псує купу (зміряно 2026-09-01,
        // OZR_Page.Fill), або мовчки дає НЕ ТУ відповідь при обох істинних
        // операндах (зміряно у фракціях 2026-09-06). Замок -- саме те поле,
        // де брехня була б непомітною: кинута рація лишалась би відкритою.
        m_OZR_Latched = false;
        if (on)
            m_OZR_Latched = locked;

        EnableBroadcast(on);
        OZR_PublishAir(on);

        // РЯДОК СКЛАДАЄМО ПІСЛЯ ПЕРЕВІРКИ ПРАПОРЦЯ. Цей шлях біжить на КОЖНУ
        // профільну рацію в інвентарі на кожен край PTT, тож на бойовому
        // сервері з вимкненим логом конкатенації були чистою платою ні за що.
        if (OZR_Log.IsDebug())
        {
            string said = "ptt gate: " + GetType() + " air ";
            if (on)
                said += "OPEN";
            else
                said += "shut";
            said += ", broadcasting=" + IsBroadcasting().ToString();

            // The rest of what the engine routes by, on the opening only: a
            // "not heard" is then read off two such lines -- the speaker's and
            // the listener's own last one -- without guessing at either set.
            if (on)
            {
                said += ", on=" + IsOn().ToString();
                said += ", receiving=" + IsReceiving().ToString();
                said += ", index=" + GetTunedFrequencyIndex().ToString();
                said += ", " + GetTunedFrequency().ToString() + " MHz";
            }
            OZR_Log.Dbg(said);
        }
        return true;
    }

    // WHAT THE ENGINE HOLDS, AGAINST WHAT THIS MOD HOLDS (2026-12-24).
    //
    // Who hears whom is the engine's decision alone, taken on the server from
    // its own state of the two sets: switched on (SwitchOn), broadcasting
    // (EnableBroadcast), receiving (EnableReceive) and the frequency it has
    // cached. This mod calls a set alive by its energy manager and the air
    // open by its own m_OZR_Air -- and nothing compared the two. Where they
    // part, the player has ON AIR on the screen, a server that agrees the air
    // is open, and nobody hearing a word; switching the set off and on cures
    // it, because OnWorkStart writes every one of the engine's flags anew.
    // The owner met exactly that on a live server 2026-12-23, and how the two
    // had parted was not found.
    //
    // So they are compared where it costs nothing and matters most: on the
    // set the server has just opened (OZR_Module.OZR_SetAll). What is found
    // wrong is put right there and then and NAMED in the answer -- the caller
    // prints it as a warning, and that line is how the cause gets found.
    //
    //   switched on, receiving -- only for a set with an energy manager of its
    //     own. A board in a PDA is switched by whoever powers it (OZR_Wake),
    //     and switching it on from here would be talking past that.
    //   frequency -- the engine's cached number against the grid's for the
    //     same index. They differ when the number was computed past the native
    //     library; tuning to the same index makes the engine compute it anew.
    //   broadcasting -- read back AFTER the air was opened. The engine's own
    //     rule (DayZ 1.30) is that a set on 80 MHz, its bunker frequency,
    //     never transmits; on this mod's ether no set should be there at all,
    //     so a "no" that outlives the tuning above is worth a line.
    //
    // "" when the engine agrees.
    string OZR_EngineFaults()
    {
        string found = "";

        if (GetCompEM())
        {
            if (!IsOn())
            {
                SwitchOn(true);
                found = OZR_Fault(found, "the engine had it switched off (switched on)");
            }

            if (!IsReceiving())
            {
                EnableReceive(true);
                found = OZR_Fault(found, "its receiver was off (enabled)");
            }
        }

        // THE REST ONLY ON THIS MOD'S OWN ETHER. Without the native library
        // the frequencies are the game's nine, there is no grid to compare
        // with, and 80 MHz is among them: a set that does not transmit from
        // there is the game's own rule, not a fault to warn about.
        if (!OZR_Grid.Ready())
            return found;

        // Only inside the grid: past its end the native library wraps the
        // index and the grid's own arithmetic does not, so the two numbers
        // would differ with nothing wrong.
        int index = GetTunedFrequencyIndex();
        if (index >= 0 && index < OZR_Grid.Count())
        {
            float want = OZR_Grid.MHzAt(index);
            float has  = GetTunedFrequency();
            if (Math.AbsFloat(has - want) > OZR_Grid.StepMHz() * 0.1)
            {
                SetFrequencyByIndex(index);

                string freq = "the engine had it on " + has.ToString() + " MHz where index ";
                freq += index.ToString() + " is " + want.ToString() + " MHz (tuned again)";
                found = OZR_Fault(found, freq);
            }
        }

        if (!IsBroadcasting())
        {
            string mute = "the engine does not transmit from it (";
            mute += GetTunedFrequency().ToString() + " MHz)";
            found = OZR_Fault(found, mute);
        }

        return found;
    }

    private string OZR_Fault(string list, string one)
    {
        if (list == "")
            return one;

        return list + "; " + one;
    }

    // ------------------------------------------------------------- squelch
    //
    // Сплеск статики на відкриття й на закриття ефіру -- те, чим справжня
    // рація видає себе сусідам, і єдиний спосіб ПОЧУТИ, що поруч хтось
    // вийшов в ефір, не бачачи його екрана.
    //
    // Звук грає на самій рації через SEffectManager.PlaySoundOnObject, тобто
    // тривимірно, з її позиції. Тому його чують УСІ, хто поруч, а не власник
    // у навушниках: кожен клієнт, у чиєму пузирі ця рація є, програє його сам.
    //
    // Саме тому рішення й возиться синхрозмінною. Якби squelch грали там, де
    // натиснули кнопку, його чув би рівно одна людина -- та, якій він і так
    // не потрібен.
    void OZR_PublishAir(bool on)
    {
        if (!GetGame() || !GetGame().IsServer())
            return;

        // РІВНІСТЬ ВИХОДИТЬ, і саме тому лічильник чесний: номер росте лише
        // на СПРАВЖНЬОМУ краю, отже його парність і є станом ефіру.
        if (m_OZR_Air == on)
            return;

        m_OZR_Air = on;
        m_OZR_AirSeq++;
        SetSynchDirty();
    }

    override void OnVariablesSynchronized()
    {
        super.OnVariablesSynchronized();

        // ЗАСІВ ПЕРЕВІРЯЄТЬСЯ ПЕРШИМ, і порядок тут не косметичний.
        //
        // Якби спершу стояла рівність, то рація, яка приїхала закритою
        // (номер нуль -- рівність, вихід), лишилась би НЕЗАСІЯНОЮ, і засів
        // випав би на її ПЕРШЕ справжнє натискання: воно й пішло б у тишу.
        // Засівати треба на першому приїзді, яким би він не був.
        if (!m_OZR_Seeded)
        {
            m_OZR_Seeded   = true;
            m_OZR_SeqHeard = m_OZR_AirSeq;
            OZR_SquelchSaid("skipped: first sync, seeded");
            return;
        }

        if (m_OZR_AirSeq == m_OZR_SeqHeard)
            return;

        // Назад лічильник не ходить. Якщо пішов -- це вже інше життя предмета
        // (сервер перезапустили, а клієнт лишився), і догравати з нього нема
        // чого: беремо номер як є й мовчимо.
        int missed = m_OZR_AirSeq - m_OZR_SeqHeard;
        if (missed < 0)
        {
            m_OZR_SeqHeard = m_OZR_AirSeq;
            OZR_SquelchSaid("skipped: the counter went backwards, reseeded");
            return;
        }

        int from = m_OZR_SeqHeard;
        if (missed > OZR_Const.SQUELCH_REPLAY_MAX)
        {
            // ЧИСЛО ОКРЕМОЮ ЗМІННОЮ, а не виразом у дужках перед ToString():
            // цей парсер такі місця вже ламав, і рядок діагностики -- останнє,
            // на чому варто це перевіряти.
            int tooOld = missed - OZR_Const.SQUELCH_REPLAY_MAX;
            from = m_OZR_AirSeq - OZR_Const.SQUELCH_REPLAY_MAX;
            OZR_SquelchSaid("skipped: " + tooOld.ToString() + " edge(s) too old");
        }

        m_OZR_SeqHeard = m_OZR_AirSeq;

        // По краю за раз і В ПОРЯДКУ -- спершу відкриття, потім закриття.
        // Їде НОМЕР, а не напрям: напрям із номера виводиться сам, і два
        // аргументи могли б розійтись.
        for (int edge = from + 1; edge <= m_OZR_AirSeq; edge++)
            OZR_Squelch(edge);
    }

    // ОДИН РЯДОК ПРО КЛАЦАННЯ, і завжди з номерами.
    //
    // Клієнтський бік цієї механіки не має жодного іншого сліду: пропущене
    // клацання й тихе клацання звучать однаково -- ніяк. Номери кажуть, чи
    // край узагалі доїхав, і скільки їх приїхало разом.
    //
    // Рядок складається ПІСЛЯ перевірки прапорця (D225): шлях біжить на кожен
    // край кожної рації в пузирі.
    private void OZR_SquelchSaid(string what)
    {
        if (!OZR_Log.IsDebug())
            return;

        string said = "squelch: " + what + " (" + GetType();
        said += " seq=" + m_OZR_AirSeq.ToString();
        said += " heard=" + m_OZR_SeqHeard.ToString() + ")";
        OZR_Log.Dbg(said);
    }

    // Власний семпл, власний рівень -- див. CfgSoundShaders у config.cpp.
    //
    // Одноразово, без таймера: набір не зациклений, тож рушій сам зупинить
    // звук на кінці семпла й прибере його (SetAutodestroy у PlaySoundSet).
    // Раніше тут грав зациклений ванільний шип, який доводилось обривати
    // через CallLater -- і та довжина була нашою вигадкою, а не властивістю
    // звуку.
    private void OZR_Squelch(int edge)
    {
        if (!GetGame() || GetGame().IsDedicatedServer())
            return;

        // НАПРЯМ -- ПАРНІСТЬ НОМЕРА. Нуль означає закритий ефір, а номер
        // росте лише на справжньому краю (OZR_PublishAir), тож непарний край
        // -- це завжди відкриття.
        bool opening = (edge % 2) == 1;

        // ЖИВЛЕННЯ ТУТ БІЛЬШЕ НЕ ПИТАЄМО, і це не послаблення перевірки, а
        // повернення її туди, де на неї є право.
        //
        // Стояло: if (!OZR_IsPowered()) return -- «у вимкненої коробки ефіру
        // не буває». Правда, але вирішує це СЕРВЕР, і вже вирішив: ефір
        // відкривається лише через OZR_SetSpeaking, а той першою ж дією питає
        // OZR_IsPowered і мертвій рації відмовляє. Край, який доїхав, уже
        // означає, що рація була жива.
        //
        // Клієнт же читав ту саму відповідь із запізненням і не завжди --
        // у плати енергоменеджера немає взагалі, і OZR_IsPowered виводить її
        // з рушійних прапорців прийому, які на ЧУЖИЙ клієнт можуть і не
        // приїхати. Тобто перевірка з'їдала чужий, справжній край. А мовчазна
        // відмова у звуці невідрізненна від тихого звуку -- саме тому замість
        // неї тепер стоїть рядок у лозі.
        //
        // Набір вибирається за НАПРЯМОМ краю, а не за станом: стан на цю мить
        // уже новий, і питати його вдруге означало б отримати правильну
        // відповідь випадково.
        // НЕ "set": так зветься контейнер рушія, і змінна з таким іменем не
        // компілюється -- "Variable name 'set' already used as type name".
        // Той самий рід пастки, що вже ловив Debug і Step у цьому ж моді.
        string soundSet = OZR_Const.SquelchSet(OZR_Audio.SquelchRung(), opening);

        // ГІЛКОЮ, А НЕ ВИРАЗОМ: рукав передається по посиланню (out EffectSound),
        // і вибирати його тернарником у місці аргументу тут нема чим.
        bool played = false;
        if (opening)
            played = PlaySoundSet(m_OZR_SquelchOpen, soundSet, 0, 0, false);
        else
            played = PlaySoundSet(m_OZR_SquelchShut, soundSet, 0, 0, false);

        if (!played)
        {
            // Рівень WARNING, і лише на ВІДМОВІ. Набір, якого рушій не
            // знайшов, і набір, який просто тихий, зовні однакові -- обидва
            // мовчать, -- а лікуються протилежно.
            OZR_Log.Warn("squelch: the engine would not play " + soundSet + " - check CfgSoundSets and requiredAddons");
            return;
        }

        // Гучність ставимо ПІСЛЯ створення: набір ванільний, і його власний
        // рівень підібраний під тихий фоновий шум увімкненої рації, а не під
        // короткий сплеск, який мусить бути помітним. Множник приходить із
        // сервера, бо це питання балансу, а не вух.
        if (opening)
        {
            if (m_OZR_SquelchOpen)
                m_OZR_SquelchOpen.SetSoundVolume(OZR_Audio.SquelchGain());
            OZR_SquelchSaid("open played, edge " + edge.ToString());
            return;
        }

        if (m_OZR_SquelchShut)
            m_OZR_SquelchShut.SetSoundVolume(OZR_Audio.SquelchGain());
        OZR_SquelchSaid("close played, edge " + edge.ToString());
    }
}
