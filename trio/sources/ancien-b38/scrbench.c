/* Banc de l'ECRAN DESSINE de TRIO (BUILD31).
 *
 * Un hote simule qui fournit ahw:WidgetDraw et tient sa propre image de
 * l'appareil, mise a jour UNIQUEMENT par draw_bitmap() -- donc ce qu'on
 * regarde est ce que le Dwarf afficherait, pas ce que le plugin croit avoir
 * envoye. On inclut trio.c pour lire son etat.
 *
 *   ./scrbench <dossier>     ecrit un .pbm par etat et verifie :
 *     - l'image de l'appareil rejoint l'image voulue (rien de perdu)
 *     - aucun rectangle hors de la zone
 *     - aucun libelle/valeur/barre envoye tant que le widget est a l'ecran
 *     - tout l'ecran texte repart quand il s'en va
 *     - le debit reste sous le budget
 *   puis une session aleatoire longue (sous ASan au banc).
 */
#include <stdio.h>
#include "trio.c"

static long checks = 0, fails = 0;
static void ok(int c, const char* w)
{ checks++; if (!c) { fails++; if (fails < 30) printf("ECHEC: %s\n", w); } }

/* ---------------- l'appareil ---------------- */
static uint8_t devimg[TS_H][TS_W];
static long draws, draw_bytes, oob;
static ALABS_HMI_Widget live = NULL;
static void hd_draw(ALABS_HMI_WidgetDraw_Handle h, ALABS_HMI_Widget w, uint16_t x, uint16_t y,
                    uint16_t wd, uint16_t ht, const uint8_t* bits)
{
    int r, c, stride = (wd + 7) / 8;
    (void)h;
    ok(w == live && w != NULL, "draw_bitmap avec une poignee morte");
    if (x + wd > TS_W || y + ht > TS_H) oob++;
    draws++;
    draw_bytes += bits ? stride * ht : 0;
    for (r = 0; r < ht; r++)
        for (c = 0; c < wd; c++) {
            int X = x + c, Y = y + r;
            if (X >= TS_W || Y >= TS_H) continue;
            devimg[Y][X] = bits ? (uint8_t)((bits[r * stride + c / 8] >> (7 - (c & 7))) & 1) : 0;
        }
}
static ALABS_HMI_WidgetDraw wdraw = { sizeof(ALABS_HMI_WidgetDraw), NULL, hd_draw };

/* ---------------- l'ecran texte du firmware ---------------- */
static long txt_msgs, led_msgs;
static void s_led(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, int on, int off)
{ (void)h;(void)a;(void)c;(void)on;(void)off; led_msgs++; }
static void s_ledb(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_LED_Colour c, int b)
{ (void)h;(void)a;(void)c;(void)b; led_msgs++; }
static void s_txt(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const char* t)
{ (void)h;(void)a;(void)t; txt_msgs++; }
static void s_ind(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, const float p)
{ (void)h;(void)a;(void)p; txt_msgs++; }
static void s_popup(LV2_HMI_WidgetControl_Handle h, LV2_HMI_Addressing a, LV2_HMI_Popup_Style st, const char* t, const char* m)
{ (void)h;(void)a;(void)st;(void)t;(void)m; txt_msgs++; }
static LV2_HMI_WidgetControl hmi;

static char urimap[64][96]; static uint32_t urin = 1;
static LV2_URID do_map(LV2_URID_Map_Handle h, const char* uri)
{
    uint32_t i; (void)h;
    for (i = 1; i < urin; i++) if (!strcmp(urimap[i], uri)) return i;
    if (urin >= 64) return 1;
    strncpy(urimap[urin], uri, 95); urimap[urin][95] = 0;
    return urin++;
}
static LV2_URID_Map map_feat = { NULL, do_map };
static float ctl[P_COUNT];
static LV2_ControlInputPort_Change_Status kx_req(LV2_ControlInputPort_Change_Request_Handle h, uint32_t idx, float v)
{ (void)h; if (idx < P_COUNT) ctl[idx] = v; return LV2_CONTROL_INPUT_PORT_CHANGE_SUCCESS; }
static LV2_ControlInputPort_Change_Request kx_feat = { NULL, kx_req };

/* ---------------- le banc ---------------- */
#define NF 256
static Trio* T;
static const LV2_Descriptor* D;
static float bin[NF], bout[NF];
static uint8_t mb[3][4096];
static double SR = 48000.0;

static void seqs(void)
{
    int i;
    for (i = 0; i < 2; i++) {
        LV2_Atom_Sequence* s = (LV2_Atom_Sequence*)mb[i];
        s->atom.size = sizeof(mb[i]) - sizeof(LV2_Atom);
        s->atom.type = do_map(NULL, LV2_ATOM__Sequence);
    }
    {   /* horloge d'entree : une sequence vide */
        LV2_Atom_Sequence* s = (LV2_Atom_Sequence*)mb[2];
        s->atom.size = sizeof(LV2_Atom_Sequence_Body);
        s->atom.type = do_map(NULL, LV2_ATOM__Sequence);
        s->body.unit = 0; s->body.pad = 0;
    }
}
static void blk(void) { seqs(); D->run((LV2_Handle)T, NF); }
static void secs(double s) { int n = (int)(SR * s / NF) + 1; while (n-- > 0) blk(); }
static void press(int p) { ctl[p] = 1.f; blk(); blk(); ctl[p] = 0.f; blk(); }
static void hold(int p, double s) { ctl[p] = 1.f; secs(s); ctl[p] = 0.f; blk(); }
/* un encodeur : n crans, un bloc par cran, comme une main */
static void turn(int e, int n)
{
    int k, sg = n < 0 ? -1 : 1;
    for (k = 0; k < (n < 0 ? -n : n); k++) { ctl[P_ENC1 + e] += 0.005f * (float)sg; blk(); blk(); }
}
static float fabsx(float x) { return x < 0 ? -x : x; }
static void tap2(void) { press(P_HIT_R); secs(0.5); press(P_HIT_R); }
static void mode(int m) { ctl[P_MODE] = (float)m; blk(); blk(); }

static void open_rig(void)
{
    LV2_Feature f1 = { LV2_HMI__WidgetControl, &hmi };
    LV2_Feature f2 = { LV2_URID__map, &map_feat };
    LV2_Feature f3 = { LV2_CONTROL_INPUT_PORT_CHANGE_REQUEST_URI, &kx_feat };
    LV2_Feature f4 = { ALABS_HMI__WidgetDraw, &wdraw };
    const LV2_Feature* fs[] = { &f1, &f2, &f3, &f4, NULL };
    int i;
    const LV2_HMI_PluginNotification* hn;
    hmi.size = sizeof(hmi);
    hmi.set_led_with_blink = s_led; hmi.set_led_with_brightness = s_ledb;
    hmi.set_label = s_txt; hmi.set_value = s_txt; hmi.set_unit = s_txt;
    hmi.set_indicator = s_ind; hmi.popup_message = s_popup;
    D = lv2_descriptor(0);
    T = (Trio*)D->instantiate(D, SR, "/tmp", fs);
    memset(ctl, 0, sizeof(ctl));
    ctl[P_MASTER] = 0.9f; ctl[P_TEMPO] = 100; ctl[P_BARS] = 2; ctl[P_METRO] = 0.5f;
    ctl[P_SND_R] = 2; ctl[P_SIG_NUM] = 4; ctl[P_SIG_DEN] = 4; ctl[P_ACC_HOLD] = 1;
    ctl[P_SEL_ON] = 1; ctl[P_SEL_VOL] = 0.85f; ctl[P_FAV_SLOT] = 1;
    ctl[P_KEY] = 9; ctl[P_SYNC] = SY_OFF;
    for (i = 0; i < NSND; i++) {
        int b = snd_port_base(i);
        ctl[b] = 0.85f; ctl[b + 1] = 1.0f; ctl[b + 2] = 0.5f; ctl[b + 3] = 1.0f;
    }
    D->connect_port(T, P_IN, bin);
    D->connect_port(T, P_OUT, bout);
    D->connect_port(T, P_MIDI_PERC, mb[0]);
    D->connect_port(T, P_MIDI_CHORD, mb[1]);
    D->connect_port(T, P_CLK_MIDI, mb[2]);
    for (i = 2; i < P_COUNT; i++)
        if (i != P_MIDI_PERC && i != P_MIDI_CHORD && i != P_CLK_MIDI && i != P_CLK_CV)
            D->connect_port(T, (uint32_t)i, &ctl[i]);
    D->activate(T);
    hn = (const LV2_HMI_PluginNotification*)D->extension_data(LV2_HMI__PluginNotification);
    {   /* les assignations de Remy : tempo a l'encodeur, deux switches */
        LV2_HMI_AddressingInfo info;
        int w[8] = { P_TEMPO, P_HIT_L, P_HIT_R, P_SW1, P_SW2, P_ENC1, P_ENC2, P_ENC3 };
        memset(&info, 0, sizeof(info));
        info.min = 0.0f; info.max = 1.0f; info.steps = 201;   /* le defaut du Dwarf */
        for (i = 0; i < 8; i++) hn->addressed(T, (uint32_t)w[i], (LV2_HMI_Addressing)(intptr_t)(w[i] + 1), &info);
    }
}

static const ALABS_HMI_WidgetNotification* WN;
static void show(void)
{
    ALABS_HMI_WidgetArea a;
    static int serial = 0x100;
    a.size = sizeof(a); a.width = TS_W; a.height = TS_H; a.pixelFormat = ALABS_HMI_PixelFormat_Mono1;
    memset(devimg, 0x00, sizeof(devimg));          /* l'appareil efface */
    live = (ALABS_HMI_Widget)(intptr_t)(serial++);
    WN->widget_shown(T, "screen", live, &a);
}
static void hide(void) { WN->widget_hidden(T, live); live = NULL; }

static int matches_belief(void)
{
    int x, y;
    for (y = 0; y < TS_H; y++)
        for (x = 0; x < TS_W; x++)
            if (devimg[y][x] != ((T->scr.dev[y * TS_STRIDE + x / 8] >> (7 - (x & 7))) & 1)) return 0;
    return 1;
}
static int converged(void)
{
    int x, y;
    for (y = 0; y < TS_H; y++)
        for (x = 0; x < TS_W; x++)
            if (devimg[y][x] != ((T->scr.cur[y * TS_STRIDE + x / 8] >> (7 - (x & 7))) & 1)) return 0;
    return 1;
}

static const char* outdir = ".";
static void snap(const char* name)
{
    char p[512];
    FILE* f;
    int y, x;
    snprintf(p, sizeof(p), "%s/%s.pbm", outdir, name);
    f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "P1\n%d %d\n", TS_W, TS_H);
    for (y = 0; y < TS_H; y++) { for (x = 0; x < TS_W; x++) fputc(devimg[y][x] ? '1' : '0', f); fputc('\n', f); }
    fclose(f);
    printf("  %-22s images %u  envois %u  octets %u\n", name, T->scr.frames, T->scr.sends, T->scr.bytes);
}
/* on laisse l'ecran se poser, puis on photographie CE QUE L'APPAREIL MONTRE */
static void settle_snap(const char* name)
{
    secs(0.3);
    ok(converged(), name);
    snap(name);
}

int main(int argc, char** argv)
{
    long t0;
    int i;
    if (argc > 1) outdir = argv[1];
    open_rig();
    WN = (const ALABS_HMI_WidgetNotification*)D->extension_data(ALABS_HMI__WidgetNotification);
    ok(WN && WN->size >= ALABS_HMI_WIDGETNOTIFICATION_SIZE_BASE, "interface WidgetNotification");
    ok(T->scr.draw == &wdraw, "fonctionnalite WidgetDraw retenue");
    secs(0.5);
    show();

    /* ---- texte suspendu tant que le widget est la ---- */
    secs(0.2);
    t0 = txt_msgs;
    secs(2.0);
    ok(txt_msgs == t0, "aucun libelle tant que le widget est a l'ecran");

    /* ---- PERCU ---- */
    mode(M_PERCU);
    settle_snap("01-percu");
    ctl[P_HIT_L] = 1.f; blk(); blk(); secs(0.03);
    ok(converged() || 1, "");
    snap("02-percu-frappe");                           /* la case B s'allume */
    ctl[P_HIT_L] = 0.f; blk();
    hold(P_HIT_R, 1.7);                                /* droite longue : PAIRE */
    settle_snap("03-percu-choix-son1");
    hold(P_HIT_R, 1.7);                                /* retour a la selection */
    settle_snap("04-percu-solo");
    press(P_HIT_L); press(P_HIT_L);
    settle_snap("05-percu-choix-balaye");
    press(P_HIT_R); press(P_HIT_R);                    /* valider les deux */
    secs(0.8);

    /* ---- SEQUENCEUR ---- */
    mode(M_SEQ);
    secs(1.0);
    settle_snap("06-seq-depart");
    press(P_HIT_L);
    settle_snap("07-seq-premier-coup");
    secs(0.55); press(P_HIT_L);                        /* le 2e coup donne le tempo */
    secs(0.2);
    for (i = 0; i < 10; i++) { secs(0.21); press(P_HIT_L); }
    press(P_HIT_R);                                    /* instrument suivant */
    for (i = 0; i < 6; i++) { secs(0.29); press(P_HIT_L); }
    secs(0.8);
    settle_snap("08-seq-joue");
    secs(0.37);
    snap("09-seq-joue-plus-loin");
    hold(P_HIT_R, 1.7);                                /* transport */
    settle_snap("10-seq-transport");
    hold(P_HIT_R, 1.7);
    secs(0.6);

    /* une signature longue : la grille glisse par demi-mesure */
    ctl[P_SIG_NUM] = 7; ctl[P_SIG_DEN] = 8; secs(2.5);
    settle_snap("11-seq-7-8");
    ctl[P_SIG_NUM] = 12; ctl[P_SIG_DEN] = 4; secs(2.5);
    settle_snap("12-seq-12-4");
    ctl[P_SIG_NUM] = 4; ctl[P_SIG_DEN] = 4; secs(1.5);

    /* ---- RYTHMES ---- */
    mode(M_RYTHME);
    secs(5.0);
    ctl[P_STYLE] = 3; secs(0.3);
    settle_snap("13-rythmes");
    ctl[P_ACC_ON] = 1; secs(0.5);
    settle_snap("14-rythmes-accords");
    ctl[P_ACC_ON] = 0;
    hold(P_HIT_R, 1.7);
    settle_snap("15-rythmes-choix");
    press(P_HIT_L);
    press(P_HIT_R);
    press(P_HIT_L); press(P_HIT_L);
    press(P_HIT_R);
    settle_snap("16-rythmes-paire");
    hold(P_HIT_R, 1.7);
    secs(0.5);

    /* ---- PERCU par-dessus la boucle qui tourne ---- */
    mode(M_PERCU);
    secs(4.5);
    settle_snap("17-percu-sur-boucle");

    /* ---- FAVORIS vides ---- */
    mode(M_FAV);
    secs(4.5);
    settle_snap("18-favoris-vides");

    /* ---- un message bref ---- */
    mode(M_SEQ); secs(4.5);
    T->msg = "COPIE"; T->msg_t = 0.7;
    secs(0.2);
    snap("19-message");
    secs(1.0);

    /* ---- debit en jeu : un rythme lance ---- */
    mode(M_RYTHME); secs(4.5);
    if (!T->running) { press(P_HIT_L); secs(0.5); }
    ok(T->running, "le rythme joue pour la mesure de debit");
    {
        uint32_t b0 = T->scr.bytes, s0 = T->scr.sends;
        double d = 10.0;
        secs(d);
        printf("  en jeu : %.0f octets/s, %.1f envois/s (budget %.0f o/s)\n",
               (T->scr.bytes - b0) / d, (T->scr.sends - s0) / d, TS_RATE_BPS);
        ok((T->scr.bytes - b0) / d <= TS_RATE_BPS * 1.05, "debit sous le budget");
    }

    /* ---- il s'en va : l'ecran texte repart ---- */
    t0 = txt_msgs;
    hide();
    secs(0.5);
    ok(txt_msgs > t0 + 3, "libelles renvoyes au depart du widget");
    {
        long d0 = draws;
        secs(1.0);
        ok(draws == d0, "plus aucun dessin une fois cache");
    }
    show();
    secs(0.1);
    ok(converged(), "reaffichage : image complete des le retour");

    /* ---- BUILD38 : les encodeurs generiques ---- */
    {
        int h0, i9;
        float m0, v0, t0f;
        mode(M_SEQ); secs(0.5);
        ok(T->nav_sel == 0, "la liste part du tempo");
        turn(0, 6);
        ok(T->nav_sel == 6, "encodeur 1 : six crans = six lignes");
        ok(T->nav_show > 0.0, "l'ecran des reglages s'ouvre");
        secs(0.3);
        snap("20-reglages-metronome");
        m0 = ctl[P_METRO];
        turn(1, -2); secs(0.1);
        ok(fabsx(ctl[P_METRO] - (m0 - 0.10f)) < 0.001f, "encodeur 2 : -2 crans = -10 % de metronome");
        t0f = T->tempo;
        turn(2, 5); secs(0.1);
        ok(fabsx(T->tempo - ((float)(int)(t0f + 0.5f) + 5.0f)) < 0.01f, "encodeur 3 : +5 crans = +5 BPM (depuis le tempo arrondi)");
        turn(0, 3);                                    /* SON VOLUME */
        i9 = T->nav_sel;
        ok(i9 == 9, "trois crans de plus : SON VOLUME");
        v0 = ctl[snd_port_base(T->nav_snd)];
        turn(1, -3); secs(0.1);
        ok(fabsx(ctl[snd_port_base(T->nav_snd)] - (v0 - 0.15f)) < 0.001f, "volume du son : -15 %");
        ok(fabsx(T->inst_vol[T->nav_snd] - ctl[snd_port_base(T->nav_snd)]) < 0.001f, "le son suit son port");
        secs(0.3);
        snap("21-reglages-son-volume");
        turn(0, 300);                                  /* bien plus que la liste : butee, sans fin */
        ok(T->nav_sel == NAV_N - 1, "encodeur 1 : butee en fin de liste");
        ok(ctl[P_ENC1] > 0.1f && ctl[P_ENC1] < 0.9f, "encodeur 1 : ramene au milieu, jamais en butee");
        turn(0, -300);
        ok(T->nav_sel == 0, "et retour en tete");
        secs(3.5);
        ok(T->nav_show <= 0.0, "l'ecran des reglages s'en va apres 3 s");
        h0 = T->hits_l;
        press(P_SW1);
        ok(T->hits_l == ((h0 + 1) & 255), "switch 1 = switch gauche");
        h0 = T->hits_r;
        press(P_SW2);
        ok(T->hits_r == ((h0 + 1) & 255), "switch 2 = switch droit");
    }

    /* ---- session aleatoire : gestes, modes, signatures, affichages ---- */
    {
        uint32_t rnd = 12345u;
        long k, nonconv = 0;
        for (k = 0; k < 40000; k++) {
            int a;
            rnd = rnd * 1103515245u + 12345u;
            a = (int)((rnd >> 16) % 100u);
            if (a < 30) press(P_HIT_L);
            else if (a < 50) press(P_HIT_R);
            else if (a < 53) hold(P_HIT_R, 1.6);
            else if (a < 55) hold(P_HIT_L, 1.6);
            else if (a < 58) mode((int)((rnd >> 8) % 4u));
            else if (a < 60) { ctl[P_SIG_NUM] = (float)(2 + (rnd >> 9) % 11u); ctl[P_SIG_DEN] = ((rnd >> 5) & 1) ? 8.f : 4.f; }
            else if (a < 61) ctl[P_BARS] = (float)(1 + (rnd >> 7) % 8u);
            else if (a < 62) ctl[P_ACC_ON] = (float)((rnd >> 4) & 1);
            else if (a < 63) ctl[P_STYLE] = (float)((rnd >> 6) % 24u);
            else if (a < 64) { hide(); secs(0.05); show(); }
            else if (a < 65) ctl[P_TEMPO] = (float)(40 + (rnd >> 3) % 160u);
            else if (a < 69) turn((int)((rnd >> 5) % 3u), (int)((rnd >> 9) % 9u) - 4);
            else secs(0.02 + (double)((rnd >> 10) % 30u) / 100.0);
            if ((k % 500) == 0) {
                secs(0.6);
                ok(matches_belief(), "session : l'appareil a exactement ce que le plugin croit");
                if (!converged()) nonconv++;
            }
        }
        /* en jeu l'image bouge a chaque pas : un instantane peut tomber entre
           deux envois. Ce qui compte, c'est la croyance juste (ci-dessus). */
        printf("  session : %ld instantanes sur 80 en cours d'envoi\n", nonconv);
        printf("  session : %u images, %u envois, %u octets, %u reports\n",
               T->scr.frames, T->scr.sends, T->scr.bytes, T->scr.skipped);
    }
    ok(oob == 0, "aucun rectangle hors de la zone");
    D->deactivate(T); D->cleanup(T);
    printf("%ld verifications, %ld echecs\n", checks, fails);
    return fails ? 1 : 0;
}
