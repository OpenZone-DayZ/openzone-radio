// Кнопка «говорити».
//
// Одна клавіша на всі рації гравця -- ручні й ту, що всередині КПК, -- але
// ВІДКРИВАЄ ВОНА РІВНО ОДНУ.
//
// Списку рацій цей файл не має й не потребує. Він шле серверу один біт наміру,
// а сервер сам вирішує, кого відкрити: руки, потім слот, потім (якщо адмін
// дозволив) карго, і серед рівних -- та, яку тримали останньою. Правило й
// доказ -- у OZR_Module.OZR_PickSpeaker; тут про них знати нічого не треба.
//
// Гравець, що несе три рації на трьох частотах, одним натисканням говорив би в
// три ефіри одразу, і сказати «в цю, а не в ту» було б нічим. Ваніль цієї біди
// не має лише тому, що в неї немає кнопки: там рація везе голос ЗАВЖДИ.
//
// Через це тут немає ані згадки про КПК, ані слухачів, які тут якийсь час
// стояли. Точка розширення виявилась іншою й кращою: мод, що хоче свій
// передавач, оголошує йому ПРОФІЛЬ -- і ця клавіша починає його відкривати,
// нікого ні про що не питаючи.
//
// ЧОМУ РУЧНІЙ РАЦІЇ ВЗАГАЛІ ПОТРІБЕН PTT. У ванілі його немає: TransmitterBase
// .OnWorkStart відкриває передавач разом із живленням (EnableBroadcast(true)),
// і далі увімкнена рація везе твій голос завжди -- хоч у руках, хоч у рюкзаку.
// Тому «додати PTT» -- це не надбудова над ванільною поведінкою, а заміна їй:
// ефір тримається закритим, і клавіша його відкриває. Робиться це лише для
// ПРОФІЛЬНИХ рацій (див. OZR_Tuning.OnWorkStart), щоб чужі й ванільні
// лишились такими, якими їх зробили їхні автори.
//
// РАЦІЯ НЕ МУСИТЬ БУТИ В РУКАХ, і саме тому вибір не зводиться до долоні:
// рацію вмикають, кладуть у розвантаження й лишають руки вільними. Слот
// говорить; карго -- лише якщо сервер дозволив (PttFromCargo).
//
// ЗАЩІПКА. Одинарне натиснення -- утримання, як і було. Друге натиснення
// протягом DOUBLE_MS від першого -- замок: рація говорить далі й після того,
// як клавішу відпустили. Будь-яке наступне натиснення замок знімає.
//
// Замок -- саме те, чого перша версія цього файлу боялась вголос: відкритий
// передавач, залишений без нагляду, видає своїх власників. Тому він не мовчазний
// -- поки він стоїть, у HUD горить окремим кольором іконка (OZR_PttHud).
//
// На сервер їдуть КРАЇ, а не стан щокадру: сорок пакетів на секунду про те,
// що нічого не змінилось, -- це не PTT, а флуд. Який саме передавач відкрити,
// сервер вирішує сам, тож підміна рації посеред розмови нічого тут не ламає.
//
// THE EDGE IS NO LONGER TAKEN ON FAITH (2026-12-20). It used to be said once
// and never checked: the icon lit, the local flag went up, and whether the
// server opened anything was nobody's question. It had several ways not to --
// no body behind the identity yet, a pick the server's inventory disagreed
// with, a set that changed its place under a held key (the server shuts it
// there and then, OZR_Tuning.EEItemLocationChanged), power cycled mid-phrase
// -- and each of them left the player talking into a shut air until the key
// went up, with ON AIR on the screen. Players reported it as "sometimes you
// just cannot hear someone for a moment".
//
// So the key now holds a dialogue. The server's answer needs no packet of its
// own: the edge counter every radio already syncs for the squelch says whether
// the server's copy is open (TransmitterBase.OZR_AirOpen). While the key is
// held and that answer is "shut", the word is said again -- flagged as a
// repeat, so the server neither mistakes it for an edge nor drops it as a
// duplicate -- until the air opens or the key goes up (Insist). The same the
// other way round for a few seconds after release (WatchShut): an open
// microphone nobody shut is the worse of the two misses.
//
// Still edges and not state: a healthy press costs exactly the packets it
// cost before. Repeats exist only while something is wrong, twice a second at
// most, and the server gates them by time on its side as well.

class OZR_Ptt
{
    // БЕЗ ref: UAIDWrapper -- нативний об'єкт із приватним деструктором, і
    // скрипт ним не володіє. Ваніль тримає його так само (radialmenu.c:31).
    private static UAIDWrapper s_Key;
    private static bool s_Down    = false;

    // Защіпка й вимір подвійного натиснення.
    private static bool s_Latched   = false;
    private static int  s_LastPress = 0;
    private static const int DOUBLE_MS = 400;

    // Що вже сказано серверові.
    private static bool s_Sent     = false;
    private static bool s_SentLock = false;

    // Обхід інвентаря коштує помітно більше за читання клавіші, а відповідь
    // «чи є жива рація» між кадрами не міняється. Тому він робиться п'ять
    // разів на секунду й ЛИШЕ поки кнопку тримають: у спокої іконки немає, і
    // питати нема про що.
    private static bool s_HasRadio  = false;
    private static int  s_LookedAt  = 0;
    private static const int LOOK_EVERY_MS = 200;

    // ------------------------------------------------------- the dialogue
    //
    // Whether the SERVER's copy of some radio at hand shows the air open. Read
    // on the same inventory walk as s_HasRadio, so it is as fresh as that one
    // and costs nothing of its own.
    private static bool s_Heard  = false;

    // When the last word went to the server -- edge or repeat -- and how many
    // repeats since the last edge.
    private static int  s_SaidAt = 0;
    private static int  s_Agains = 0;

    // Whether the server has answered "open" at least once since the last edge.
    //
    // THE LATCH IS NOT A HELD KEY, and this is what keeps the two apart. A held
    // key is a hand on the button: insisting for as long as it is down is the
    // owner's rule. A latch is a decision taken once and then left alone, and
    // the sets it was taken for can go away while it stands -- the latched one
    // dropped as bait (the owner's decision of 2026-09-02), handed over, out
    // of power. Insisting then would open the NEXT radio the player carries,
    // latched, with nobody touching the key: a spare that starts talking by
    // itself, which is exactly what OnWorkStop refuses to let a latch do.
    //
    // So with the key up the word is repeated only until the latch has taken
    // once. A latch the server never opened is still healed; one that took and
    // was later lost stays lost until a hand is on the key again -- as it was
    // before there was any dialogue at all.
    private static bool s_Took   = false;

    // HOW LONG A SILENCE IS NOT YET A REFUSAL. The answer comes back as a
    // synced variable: a ping there, the server's sync interval, a ping back.
    // Half a second clears that on any connection one can play on; below it a
    // repeat would race the answer to the edge it repeats. The first two
    // repeats keep that pace, later ones slow to one a second: a server that
    // has refused for a second is not going to be talked round by haste.
    private static const int CONFIRM_MS   = 500;
    private static const int AGAIN_MAX_MS = 1000;

    // What the last release shut locally, and when. For SHUT_WATCH_MS after the
    // key goes up these are checked the same way, in the other direction.
    private static ref array<TransmitterBase> s_Closing;
    private static int  s_ShutAt = 0;
    private static const int SHUT_WATCH_MS = 3000;

    // ------------------------------------------------------- the microphone
    //
    // THIS KEY OPENS THE AIR; IT DOES NOT OPEN THE MICROPHONE (2026-12-24).
    // The voice is the game's own input (UAVoiceOverNet), which this key only
    // mirrors (OZR_Von) -- and the game stops listening to that input where it
    // goes on listening to this one. Read off the owner's client log of
    // 2026-12-23: with another mod's menu open the key went down twice, for
    // seven seconds in all, the air opened, ON AIR was lit, and the game's
    // voice never started. Nobody heard a word, and nothing on the screen or
    // in the log said why.
    //
    // So while the key is held the lamp asks the game whether its voice is on
    // (Mission.IsVoNActive -- true while the voice key is held and all the
    // time in the game's own voice-activation mode) and says so when it is
    // not. Only while the KEY is down: a latch is left standing with the hands
    // off the keys, and "no voice" then is the normal state between phrases,
    // not a fault.
    //
    // When the key went down, and whether this press has been told about in
    // the log already. The wait is there because the two inputs are read by
    // different code in the same frame or the next; the owner's log has them
    // within a millisecond of each other, so a third of a second is a wide
    // margin and still far inside one word.
    private static int  s_DownAt   = 0;
    private static bool s_MuteTold = false;
    private static const int VOICE_GRACE_MS = 300;

    static void Init()
    {
        s_Key = OZR_Const.BindInput(OZR_Const.INPUT_PTT);
    }

    static void Poll()
    {
        if (!s_Key)
            return;

        // Смерть знімає защіпку, і робиться це ТУТ, а не в OnMissionFinish.
        //
        // Місію смерть не закінчує: гравець лишається в грі, дивиться екран
        // смерті, і край відпускання клавіші вже ніколи не прийде. Защіпка
        // пережила б і смерть, і респавн, а відкритий передавач на трупі --
        // це спосіб віддати ворогові свою частоту разом із усім, що скажуть
        // біля тіла.
        //
        // Питаємо щокадру, але щось РОБИМО лише коли є що скасовувати:
        // Drop() на мертвому кожен кадр був би тим самим флудом, від якого
        // цей файл возить краї, а не стан.
        PlayerBase me = PlayerBase.Cast(GetGame().GetPlayer());
        if (!me || !me.IsAlive())
        {
            if (s_Sent || s_Latched || s_Down || s_ShutAt != 0)
            {
                OZR_Log.Dbg("ptt: player is not alive - dropping the latch and shutting the air");
                Drop();
                s_Down = false;
            }
            return;
        }

        // Сам UAInput кешувати НЕ можна: ваніль тримає обгортку й перечитує
        // вказівник щокадру (radialmenu.c, actiontargets). Робимо так само.
        UAInput i = s_Key.InputP();
        if (!i)
            return;

        bool down = i.LocalValue() > 0;

        // ПОЛЕ З ФОКУСОМ -- КЛАВІАТУРА ЗАЙНЯТА ТЕКСТОМ, і літера цієї клавіші
        // там -- літера, а не «говорити». Сира клавіша фокуса не бачить.
        // Виміряно 2026-09-29: «t» у ванільному чаті відкривала ефір (клацання
        // шумодава в усіх на частоті), а «attack» -- два натискання за
        // DOUBLE_MS -- ставило защіпку, і далі в ефір ішов звичайний голос.
        // Прив'язка -- фізична клавіша, і T за умовчанням на українській
        // розкладці друкує «е», тож у живому чаті так спрацьовувало майже
        // кожне слово.
        //
        // Утримання, яке застав фокус, відпускається. Защіпку набір не ставить
        // і не знімає: її ставили свідомо, і зняти її можна поза полем.
        if (down && OZR_Const.Typing())
            down = false;

        if (down != s_Down)
        {
            s_Down = down;

            if (down)
            {
                // Each press is asked about the microphone anew (VoiceOff).
                s_DownAt   = GetGame().GetTime();
                s_MuteTold = false;

                Pressed();
            }
        }

        // Перерахунок щокадру, але НЕ відправка: рація могла вимкнутись,
        // випасти з рук чи змінитись без жодного натиснення.
        Apply();
    }

    // Клавішу могли тримати в мить, коли КПК закрили або гравець помер. Край
    // відпускання тоді не прийде ніколи, тому мовчання доводиться вмикати
    // самим -- інакше передавач лишиться відкритим назавжди. Защіпку знімаємо
    // з тієї ж причини, і вона тут головна: вона переживе що завгодно.
    static void Drop()
    {
        s_Latched   = false;
        s_LastPress = 0;

        if (s_Sent)
        {
            LocalAir(false);
            Send(false, false, false);
        }

        s_Sent      = false;
        s_SentLock  = false;
        s_HasRadio  = false;
        s_LookedAt  = 0;

        // The dialogue ends with the mission or the body: nobody is left to
        // hold it, and a watch that outlived either would be repeating into a
        // server that has no player behind this identity.
        s_Heard     = false;
        s_Took      = false;
        s_SaidAt    = 0;
        s_Agains    = 0;
        s_ShutAt    = 0;
        if (s_Closing)
            s_Closing.Clear();

        s_DownAt    = 0;
        s_MuteTold  = false;

        OZR_PttHud.Drop();
    }

    private static void Pressed()
    {
        // Без ефіру клавіша була інертною й мовчазною (ТЗ-5 R-E3.1). Раз на
        // натиснення, не на кадр: натиснення -- свідома дія.
        if (!OZR_ClientGrid.Ready())
            OZR_Say.Toast("STR_OZR_NOT_INIT");

        int now = GetGame().GetTime();

        // Замок стоїть -- будь-яке натиснення його знімає, і подвійним воно
        // вже не рахується. Інакше «двічі, щоб зняти» плуталося б із «двічі,
        // щоб поставити», і клавіша ставала б лотереєю.
        if (s_Latched)
        {
            s_Latched   = false;
            s_LastPress = now;
            OZR_Log.Dbg("ptt: latch off");
            return;
        }

        if (s_LastPress > 0 && (now - s_LastPress) <= DOUBLE_MS)
        {
            s_Latched = true;
            OZR_Log.Dbg("ptt: latch on");
        }

        s_LastPress = now;
    }

    // Чи несе гравець хоч одну живу профільну рацію -- де завгодно, включно з
    // руками (руки теж інвентар, окремо їх перебирати не треба).
    //
    // Три умови, і жодну не можна прибрати: не передавач -- нема чим говорити;
    // вимкнений -- нема чим живитись; не профільний -- його поведінку визначає
    // не цей мод, і ваніль на ньому й так відкрита.
    //
    // Це рішення тільки про ІКОНКУ. Кого насправді відкрити, вирішує сервер за
    // своїм списком: клієнтові вірити в такому не можна.
    //
    // THE SAME WALK NOW ALSO READS THE SERVER'S ANSWER (s_Heard), which is why
    // it no longer returns on the first radio it meets: "is there one" was
    // answered by the first, "is any of them open on the server" needs them
    // all. A handful of extra iterations five times a second, and only while
    // the key is held.
    //
    // ANY radio at hand counts, not the one this side would have picked. The
    // pick is the server's, and the two sides can differ on it for a moment --
    // that difference is one of the misses this answer exists to catch. What
    // the player needs to know is whether they are on the air at all.
    private static bool LookForRadio()
    {
        s_Heard = false;

        PlayerBase p = PlayerBase.Cast(GetGame().GetPlayer());
        if (!p || !p.GetInventory())
            return false;

        array<EntityAI> items = new array<EntityAI>();
        if (!p.GetInventory().EnumerateInventory(InventoryTraversalType.PREORDER, items))
            return false;

        // Те саме правило, що в сервера (OZR_SpeakRank), і саме тому воно
        // живе на самій рації, а не тут: іконка, яка світиться там, де
        // натискання нічого не відкриє, -- це обіцянка, якої ніхто не
        // виконає. Раніше тут рахувалась будь-яка жива рація, включно з
        // рюкзачною, і кнопка мовчала при світлі.
        bool cargo = OZR_Audio.PttFromCargo();
        bool found = false;

        for (int i = 0; i < items.Count(); i++)
        {
            TransmitterBase t = TransmitterBase.Cast(items[i]);
            if (!t || !OZR_ClientGrid.For(t.GetType()))
                continue;

            if (t.OZR_SpeakRank(cargo) <= 0)
                continue;

            found = true;

            if (t.OZR_AirOpen())
                s_Heard = true;
        }
        return found;
    }

    // ЛОКАЛЬНЕ ВІДКРИТТЯ ЕФІРУ -- лише клієнтська копія прапорця вещання.
    //
    // Прочитано з бінарників 2026-09-25 (docs/ptt-air-latency.md): свій потік у
    // рацію клієнт починає лише тоді, коли в ЙОГО копії рації стоїть прапорець
    // вещання, а цю копію сервер віддає синхронізацією -- тобто через пінг і
    // два кадри після натиснення. Початок кожної фрази пропадав. Тепер прапорець
    // ставимо самі, одразу, і потік іде з першого кадру.
    //
    // Кого чути, і далі вирішує сервер по СВОЇЙ копії (OZR_Module.OZR_PickSpeaker):
    // клієнтський прапорець на сервер не їде ніяк -- ані синхронізацією (вона
    // одностороння, сервер -> клієнти), ані повідомленням (у диспетчера сервера
    // такого немає). Зайву локально відкриту рацію сервер відкидає на перевірці
    // свого прапорця, і слухачі отримують той самий один ефір, що й раніше.
    //
    // Відкриваємо верхній ярус за місцем: руки; без рук -- надягнуті; без них --
    // карго, якщо сервер дозволив. Серед рівних -- усі: мітку «тримали
    // останньою» знає лише сервер, і вибір лишається за ним. Закриваємо ті,
    // що відкрили; защіпка краю відпускання не дає, тож і не закриває.
    private static ref array<TransmitterBase> s_Opened;

    private static void LocalAir(bool on)
    {
        if (!s_Opened)
            s_Opened = new array<TransmitterBase>();
        if (!s_Closing)
            s_Closing = new array<TransmitterBase>();

        if (!on)
        {
            // What is shut here is remembered: these are the sets WatchShut
            // asks about after the key goes up.
            s_Closing.Clear();
            for (int k = 0; k < s_Opened.Count(); k++)
            {
                if (s_Opened[k])
                {
                    s_Opened[k].EnableBroadcast(false);
                    s_Closing.Insert(s_Opened[k]);
                }
            }
            s_Opened.Clear();
            return;
        }

        // A REPEAT COMES HERE WITH SETS ALREADY OPEN (Insist, 2026-12-20), and
        // it must not blink them.
        //
        // The plain way -- shut everything, open the tier anew -- takes the
        // flag down and up on a set that may be carrying a voice this very
        // frame: a repeat is sent on the server's SILENCE, and on a server slow
        // to answer that silence is only lateness. The cure for a moment of
        // dead air would be making one. So the old tier is compared with the
        // new: what left it is shut, what stayed is not touched, and a flag is
        // written only where it does not already stand.
        array<TransmitterBase> was = new array<TransmitterBase>();
        for (int w = 0; w < s_Opened.Count(); w++)
        {
            if (s_Opened[w])
                was.Insert(s_Opened[w]);
        }
        s_Opened.Clear();

        bool cargo = OZR_Audio.PttFromCargo();
        int best = 0;

        // No player or no walk leaves the new tier empty, and the comparison
        // below then shuts whatever was open -- the two early returns that
        // stood here would now leave those flags up with nobody to take them
        // down.
        PlayerBase p = PlayerBase.Cast(GetGame().GetPlayer());
        array<EntityAI> items = new array<EntityAI>();
        bool walked = false;
        if (p && p.GetInventory())
            walked = p.GetInventory().EnumerateInventory(InventoryTraversalType.PREORDER, items);

        if (walked)
        {
            for (int i = 0; i < items.Count(); i++)
            {
                TransmitterBase t = TransmitterBase.Cast(items[i]);
                if (!t || !OZR_ClientGrid.For(t.GetType()))
                    continue;

                int rank = t.OZR_SpeakRank(cargo);
                if (rank <= 0)
                    continue;

                if (rank > best)
                {
                    best = rank;
                    s_Opened.Clear();
                }

                if (rank == best)
                    s_Opened.Insert(t);
            }
        }

        for (int x = 0; x < was.Count(); x++)
        {
            if (s_Opened.Find(was[x]) < 0)
                was[x].EnableBroadcast(false);
        }

        for (int j = 0; j < s_Opened.Count(); j++)
        {
            if (!s_Opened[j].IsBroadcasting())
                s_Opened[j].EnableBroadcast(true);
        }

        OZR_Log.Dbg("ptt: air opened locally on " + s_Opened.Count().ToString() + " radio(s), rank " + best.ToString());
    }

    private static void Apply()
    {
        bool asked = s_Down || s_Latched;
        int now = GetGame().GetTime();

        if (asked)
        {
            if (now - s_LookedAt >= LOOK_EVERY_MS || s_LookedAt == 0)
            {
                s_LookedAt = now;
                s_HasRadio = LookForRadio();
            }
        }
        else
        {
            // Наступне натиснення мусить дивитись наново, а не вірити тому, що
            // бачили минулого разу.
            s_LookedAt = 0;
        }

        bool want = asked && s_HasRadio;
        bool lock = want && s_Latched;

        // Край защіпки -- теж край, і возити його доводиться окремо: коли
        // клавішу тримають і в цю мить ставлять замок, want не міняється
        // ЗОВСІМ (був true, лишився true), і сервер про замок не дізнався б
        // ніколи. А різниця між утриманням і замком для нього суттєва:
        // кинуту рацію з замком він лишає говорити, а з утриманням -- ні.
        if (want != s_Sent || lock != s_SentLock)
        {
            // Спершу локальний прапорець, потім біт серверові: потік має
            // піти в той самий кадр, а не після відповіді.
            if (want != s_Sent)
                LocalAir(want);

            Send(want, lock, false);
            s_Sent     = want;
            s_SentLock = lock;

            // Every edge starts the dialogue over: the wait for an answer is
            // counted from THIS word, and repeats of the previous one are
            // history. A closing edge arms the watch on what it shut; an
            // opening one disarms it -- the key is down again, and "still
            // open" is now the right answer.
            s_SaidAt = now;
            s_Agains = 0;
            s_Took   = false;
            s_ShutAt = 0;
            if (!want)
                s_ShutAt = now;
        }
        else if (want)
        {
            Insist(now, lock);
        }
        else
        {
            WatchShut(now);
        }

        // Іконка горить РІВНО поки йде передача. Постійна лампочка «рація при
        // тобі» нічого не повідомляє: рацію видно в інвентарі й так, а те, що
        // світиться завжди, перестає читатись саме тоді, коли має значення.
        //
        // AND IT NO LONGER PROMISES WHAT THE SERVER HAS NOT DONE. Once a repeat
        // has gone out and the air is still shut, the label says so (MODE_WAIT)
        // instead of ON AIR. Not from the first frame: every healthy press
        // spends its first moments unanswered, and a label that blinked "wait"
        // on each of them would be the lamp that is always on, inverted.
        int mode = OZR_PttHud.MODE_NONE;
        if (want)
        {
            mode = OZR_PttHud.MODE_LIVE;
            if (s_Latched)
                mode = OZR_PttHud.MODE_LOCK;

            if (s_Agains > 0)
            {
                if (!s_Heard)
                    mode = OZR_PttHud.MODE_WAIT;
            }

            // LAST, so it wins over the rest: with the microphone shut it does
            // not matter what the server did with the air -- nothing is said
            // into it. Only under a held key (see s_DownAt).
            if (s_Down)
            {
                if (VoiceOff(now))
                    mode = OZR_PttHud.MODE_MUTE;
            }
        }
        OZR_PttHud.Set(mode);
    }

    // THE KEY IS HELD -- IS THE GAME'S VOICE ON?
    //
    // The first VOICE_GRACE_MS of a press answer "yes" unasked: the game reads
    // its voice input in its own place in the frame. After that the answer is
    // the game's, every frame -- the lamp changes back the moment the voice
    // starts, which is what a player holding this key and then pressing the
    // voice key as well (mirroring off, or the binding removed) has to see.
    //
    // One line in the log per press, at Info: this is the client-side trace of
    // "they did not hear me" that used to leave none, and it has to be there
    // without the debug log.
    private static bool VoiceOff(int now)
    {
        if (now - s_DownAt < VOICE_GRACE_MS)
            return false;

        Mission m = GetGame().GetMission();
        if (!m)
            return false;

        if (m.IsVoNActive())
            return false;

        if (!s_MuteTold)
        {
            s_MuteTold = true;
            OZR_Log.Info("ptt: the key is down and the game's voice is off - nothing is said into the air");
        }
        return true;
    }

    // THE KEY IS HELD -- IS THE AIR OPEN ON THE SERVER?
    //
    // Runs every frame the key is held and nothing changed, and does nothing
    // on almost all of them: the answer (s_Heard) is refreshed by the look
    // five times a second, and a repeat goes out only when that answer is
    // "shut" AND the server has had its time to give a better one.
    //
    // The wait is counted from the last word, so the two ways of getting here
    // pace themselves differently, and that is intended. A fresh press waits
    // CONFIRM_MS -- the answer is still travelling. An air the server shut in
    // mid-phrase (the set changed its place, power blinked) is found with the
    // last word long past, and the repeat goes at once: there is no answer in
    // flight to wait for, only a player talking into nothing.
    //
    // No limit on the count. The owner's rule is "for as long as the key is
    // held", and a server that will never open -- a set it considers dead --
    // costs one small packet a second and says so on the screen.
    private static void Insist(int now, bool lock)
    {
        if (s_Heard)
        {
            s_Took = true;

            if (s_Agains > 0)
            {
                // The line that turns "players say it happens" into a count.
                OZR_Log.Info("ptt: the server opened the air after " + s_Agains.ToString() + " repeat(s)");
                s_Agains = 0;
            }
            return;
        }

        // Key up, latch standing, and it has taken once: not this method's
        // air to re-open (see s_Took). Nested, not chained with && -- the
        // habit of this file wherever a wrong answer would be silent.
        if (!s_Down)
        {
            if (s_Took)
                return;
        }

        int wait = CONFIRM_MS;
        if (s_Agains >= 2)
            wait = AGAIN_MAX_MS;

        if (now - s_SaidAt < wait)
            return;

        // ONE MORE LOOK BEFORE SPEAKING. s_Heard is as old as the last look --
        // up to LOOK_EVERY_MS -- and the answer may have landed since. A
        // repeat walks the inventory anyway (LocalAir below), so asking first
        // costs a second walk only on the frames where a packet was about to
        // go, and saves the packet whenever the answer was merely late. No
        // radio at all is not this method's business: the next frame turns
        // that into a closing edge.
        s_LookedAt = now;
        s_HasRadio = LookForRadio();
        if (s_Heard || !s_HasRadio)
            return;

        // The local flag goes up again as well, on whatever is at hand NOW.
        // Two reasons, and either is enough: the server's sync of a shut air
        // overwrites this side's copy of the flag, and the top tier may not
        // be what it was when the key went down. LocalAir(true) is built to
        // be called over an open tier: it shuts what left and leaves standing
        // flags alone.
        LocalAir(true);

        Send(true, lock, true);
        s_SaidAt = now;
        s_Agains++;
    }

    // THE KEY IS UP -- IS THE AIR SHUT ON THE SERVER?
    //
    // The mirror of Insist and the cheaper half: no inventory walk, only the
    // sets the release itself shut, and only for SHUT_WATCH_MS after it.
    //
    // A set that is no longer on this player is not asked about. Dropped on a
    // held key, it was shut by the server the moment it left (and a repeat
    // could not reach it anyway: the closing pass walks the inventory).
    // Dropped on the LATCH, it is open on purpose -- the owner's decision of
    // 2026-09-02 -- and repeating "shut" at it would be arguing with that.
    private static void WatchShut(int now)
    {
        if (s_ShutAt == 0)
            return;

        if (now - s_ShutAt > SHUT_WATCH_MS)
        {
            // WARNING, not Info: the key is up, the word was said several
            // times, and the server still shows an open air on a set this
            // player carries. That is an open microphone.
            if (s_Agains > 0 && StillOpen())
                OZR_Log.Warn("ptt: the key is up and the server still shows the air open after " + s_Agains.ToString() + " repeat(s)");

            s_ShutAt = 0;
            s_Agains = 0;
            if (s_Closing)
                s_Closing.Clear();
            return;
        }

        int wait = CONFIRM_MS;
        if (s_Agains >= 2)
            wait = AGAIN_MAX_MS;

        if (now - s_SaidAt < wait)
            return;

        if (!StillOpen())
        {
            s_ShutAt = 0;
            s_Agains = 0;
            if (s_Closing)
                s_Closing.Clear();
            return;
        }

        Send(false, false, true);
        s_SaidAt = now;
        s_Agains++;
    }

    private static bool StillOpen()
    {
        if (!s_Closing)
            return false;

        Man me = GetGame().GetPlayer();
        if (!me)
            return false;

        for (int k = 0; k < s_Closing.Count(); k++)
        {
            TransmitterBase t = s_Closing[k];
            if (!t)
                continue;

            if (t.GetHierarchyRootPlayer() != me)
                continue;

            if (t.OZR_AirOpen())
                return true;
        }
        return false;
    }

    // Ручна рація: пара СЛУЖБИ ядра, а не сторінка КПК -- прилад тут інший, і
    // ворота приладу до нього не стосуються. Два біти їдуть маленьким JSON
    // (OZR_PttWire); слова true/false складаються гілкою, а не ToString():
    // форму на проводі задає JSON, а не те, як рушій друкує bool.
    //
    // `again` marks a REPEAT (see OZR_PttWire.Again). The field is written only
    // when it is true: an edge keeps the exact two-bit shape it always had, and
    // the server's default for a missing field is the right one.
    private static void Send(bool on, bool locked, bool again)
    {
        string json = "{\"On\":";
        if (on)
            json += "true";
        else
            json += "false";
        json += ",\"Locked\":";
        if (locked)
            json += "true";
        else
            json += "false";
        if (again)
            json += ",\"Again\":true";
        json += "}";

        OZ_Rpc.ServiceRequest(OZR_Const.SERVICE, OZR_Const.OP_PTT, json);

        // Info, щоб рядок стояв у КЛІЄНТСЬКОМУ лозі поруч із «von: ...».
        // Дві половини однієї клавіші -- наша й ванільна -- інакше живуть у
        // різних місцях: PTT видно на сервері, голос не видно ніде, і
        // питання «чи спрацювали обидві» не має спостережуваної відповіді.
        // Раз на натискання; натискання -- не кадр циклу.
        string said = "ptt: key ";
        if (on)
            said += "DOWN";
        else
            said += "up";
        if (locked)
            said += " (latched)";
        // A repeat is not a press, but it belongs in the same place in the
        // log: next to the press it repeats, with its number.
        //
        // The number in its own variable, not as a bracketed expression before
        // ToString(): this parser has broken on that form before (OZR_Tuning).
        if (again)
        {
            int nth = s_Agains + 1;
            said += " - said AGAIN, the server shows the opposite (repeat " + nth.ToString() + ")";
        }
        OZR_Log.Info(said);
    }
}
