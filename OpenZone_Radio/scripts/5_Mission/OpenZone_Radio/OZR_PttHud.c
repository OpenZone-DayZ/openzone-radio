// Лампочка передавача.
//
// ГОРИТЬ РІВНО ПОКИ ЙДЕ ПЕРЕДАЧА -- поки тримають клавішу або поки стоїть
// защіпка. В усіх інших випадках її на екрані немає взагалі.
//
// Перша версія світилась постійно, поки при гравцеві є жива рація, і показувала
// «ефір закритий» окремим сірим станом. Це помилка того ж роду, що й індикатор,
// який ніколи не гасне: лампочка, яка горить завжди, перестає читатись саме в
// ту мить, коли починає щось означати. Те, що рація при тобі, видно в
// інвентарі; знати треба інше -- чи чути тебе просто зараз.
//
// Підпис розрізняє два випадки, які на вигляд однакові:
//   ON AIR -- говоримо, поки тримають клавішу;
//   LOCKED -- защіпка: говоритимемо й після того, як клавішу відпустили.
//
// І ще два, коли клавішу тримають, а чути гравця нікому (2026-12-20, -24):
//   NO AIR YET -- сервер ефіру ще не відкрив (MODE_WAIT);
//   NO VOICE   -- голос самої гри вимкнений: ефір відкрито в тишу (MODE_MUTE).
//
// Другий -- це те, чим видають себе цілими групами, тож він мусить читатись з
// кутка ока. Іконка в обох випадках біла: колір тут не носить значення, його
// носить сама поява іконки.
//
// Віджет живе на робочій області, поза будь-яким меню, і на нього не можна
// клікнути: див. ignorepointer у розкладці.

class OZR_PttHud
{
    static const int MODE_NONE = 0;   // ховаємось: нічого не передається
    static const int MODE_LIVE = 1;   // говоримо, поки тримають клавішу
    static const int MODE_LOCK = 2;   // защіпка: говоримо й далі

    // The key is held, the word was said more than once, and the server's copy
    // of the radio still shows a shut air (OZR_Ptt.Insist, 2026-12-20). The
    // one case where the lamp used to lie: ON AIR over an air nobody opened.
    // The icon stays -- the key IS doing something, it is asking -- and the
    // label carries the difference, as it does for the latch.
    static const int MODE_WAIT = 3;

    // The key is held and the game's own voice is off (OZR_Ptt.VoiceOff,
    // 2026-12-24): the air may well be open, and nothing is said into it. The
    // other case where the lamp used to lie, from the other end -- the first
    // was a server that had not opened the air, this is a microphone nobody
    // opened.
    static const int MODE_MUTE = 4;

    private static const string LAYOUT = "OpenZone_Radio/gui/layouts/ozr_ptt.layout";

    // Відступ від правого краю й доля висоти екрана. Правий бік -- єдина
    // частина HUD DayZ, де ваніль нічого не малює: знизу по центру квікбар,
    // знизу зліва значки й дії, зверху зліва чат.
    //
    // 236 = ширина картки (212, ozr_ptt.layout) + 24 від краю. Картку
    // розширено 2026-12-24 під найдовший підпис, і відступ від краю лишився
    // тим самим; міняти одне без другого означає винести картку за екран.
    private static const int   MARGIN_X = 236;
    private static const float SCREEN_Y = 0.58;

    private static Widget      s_Root;
    private static ImageWidget s_Icon;
    private static TextWidget  s_State;

    // -1, а не MODE_NONE: перший же виклик мусить пофарбувати віджет, навіть
    // якщо режим виявився нульовим.
    private static int s_Mode = -1;

    private static bool s_Failed = false;

    static void Set(int mode)
    {
        if (mode == s_Mode)
            return;

        if (!Build())
            return;

        s_Mode = mode;

        if (mode == MODE_NONE)
        {
            s_Root.Show(false);
            return;
        }

        string text = "#STR_OZR_PTT_LIVE";
        if (mode == MODE_LOCK)
            text = "#STR_OZR_PTT_LOCK";
        if (mode == MODE_WAIT)
            text = "#STR_OZR_PTT_WAIT";
        if (mode == MODE_MUTE)
            text = "#STR_OZR_PTT_MUTE";

        // КОЛЬОРИ ЖИВУТЬ У РОЗКЛАДЦІ. Тут стояли чотири SetColor, які на
        // кожній зміні режиму перефарбовували те, що ozr_ptt.layout уже
        // оголосив -- тобто авторські кольори з розкладки не було видно
        // жодного разу, і правити їх довелося б у скрипті. Підкладка темна й
        // напівпрозора, іконка й підпис білі: біле по світлому небу або по
        // снігу інакше не читається взагалі.
        s_State.SetText(text);
        s_Root.Show(true);
    }

    // Гравець помер, місія скінчилась -- віджет мусить піти з екрана разом із
    // нею, інакше він переживе меню й повисне поверх головного.
    static void Drop()
    {
        if (!s_Root)
            return;

        s_Root.Unlink();
        s_Root  = null;
        s_Icon  = null;
        s_State = null;
        s_Mode  = -1;
    }

    private static bool Build()
    {
        if (s_Root)
            return true;

        // Одна скарга на сесію: цей метод кличеться з кожного кадру, і
        // зламана розкладка залила б лог за хвилину.
        if (s_Failed)
            return false;

        s_Root = GetGame().GetWorkspace().CreateWidgets(LAYOUT);
        if (!s_Root)
        {
            s_Failed = true;
            OZR_Log.Error("ptt icon: cannot create " + LAYOUT);
            return false;
        }

        s_Icon  = ImageWidget.Cast(s_Root.FindAnyWidget("PttIcon"));
        s_State = TextWidget.Cast(s_Root.FindAnyWidget("PttState"));

        if (!s_Icon || !s_State)
        {
            s_Failed = true;
            OZR_Log.Error("ptt icon: PttIcon or PttState missing from " + LAYOUT);
            Drop();
            return false;
        }

        Place();
        return true;
    }

    private static void Place()
    {
        // GetScreenSize -- ГЛОБАЛЬНА функція, не метод CGame: у GetGame() такої
        // немає, і виклик через нього не компілюється.
        int w, h;
        GetScreenSize(w, h);

        float fh = h;
        s_Root.SetPos(w - MARGIN_X, fh * SCREEN_Y);
    }
}
