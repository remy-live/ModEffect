/* test_finisher.c — Finisher sur cette machine, sous les sanitizers.
   Le plugin entier est inclus (ses fonctions sont statiques) et tourne avec le strict minimum d'hôte : les
   ports sur de simples flottants, la demande de changement de port (c'est ainsi que les encodeurs de la
   page écrivent ROUTE, les niveaux, les réglages), et un écran qui reçoit les bandes d'image.
   Ce qu'on vérifie ici, ce sont les règles ; l'identité avec le build installé se vérifie au banc
   différentiel (../../bench), pas ici. */
#include "fin-harness.h"

static void two_pages_two_feet(void)
{
    rig(); secs(0.3);
    CHECK(f->page == PAGE_ROUTE && !f->match);
    press(P_SW1); CHECK(f->page == PAGE_TONE);                 /* pied 1 : l'autre page */
    press(P_SW1); CHECK(f->page == PAGE_ROUTE);
    press(P_SW2); CHECK(f->match && port[P_MATCH] == 1.f);     /* pied 2 : MATCH, et le port le dit */
    press(P_SW1); press(P_SW2); CHECK(!f->match && port[P_MATCH] == 0.f);   /* ... sur les deux pages */
}

static void route_page(void)
{
    rig(); secs(0.3);
    turn(P_ENC1, 2); CHECK(f->route == ROUTE_MIX && port[P_ROUTE] == (float)ROUTE_MIX);
    turn(P_ENC1, 9); CHECK(f->route == ROUTE_SERIES);          /* bute au bout */
    turn(P_ENC1, -9); CHECK(f->route == ROUTE_SPLIT);
    turn(P_ENC2, 2); CHECK(f->jack == L_OUT1);
    turn(P_ENC3, 2); CHECK(fabsf(port[P_OUT1_GAIN] - 1.f) < 1e-4f);        /* un cran : un demi-dB */
    turn(P_ENC3, 60); CHECK(port[P_OUT1_GAIN] == lvl_max[L_OUT1]);         /* bute au maximum de la prise */
    turn(P_ENC2, -2); turn(P_ENC3, -200); CHECK(port[P_IN1_GAIN] == lvl_min[L_IN1]);
}

static void routings(void)
{
    /* une seule entrée nourrie : où elle ressort dit le routage (on laisse passer le changement, puis on mesure) */
    rig(); amp2 = 0.f; secs(0.3); secs(0.3); CHECK(peak1 > 0.05f && peak2 < 1e-4f);                         /* SPLIT */
    port[P_ROUTE] = ROUTE_CROSS;  secs(0.3); secs(0.3); CHECK(peak1 < 1e-4f && peak2 > 0.05f);
    port[P_ROUTE] = ROUTE_MIX;    secs(0.3); secs(0.3); CHECK(peak1 > 0.05f && fabsf(peak1 - peak2) < 1e-6f);
    port[P_ROUTE] = ROUTE_BOTH;   secs(0.3); secs(0.3); CHECK(peak1 > 0.05f && fabsf(peak1 - peak2) < 1e-6f);
    port[P_ROUTE] = ROUTE_SERIES; secs(0.3); secs(0.3); CHECK(peak1 > 0.05f && fabsf(peak1 - peak2) < 1e-6f && port[P_LATENCY] == 128.f);
    port[P_ROUTE] = ROUTE_LINK;   secs(0.3); secs(0.3); CHECK(peak1 > 0.05f && peak2 < 1e-4f && port[P_LATENCY] == 64.f);
    rig(); amp1 = 0.f; port[P_ROUTE] = ROUTE_BOTH; secs(0.3); secs(0.3); CHECK(peak1 < 1e-4f && peak2 < 1e-4f);   /* 1>BOTH n'écoute pas IN 2 */
    port[P_ROUTE] = ROUTE_SERIES; secs(0.3); secs(0.3); CHECK(peak1 < 1e-4f && peak2 < 1e-4f);                    /* SERIES non plus */
}

static void never_over_the_ceiling(void)
{
    rig(); amp1 = amp2 = 1.5f; port[P_IN1_GAIN] = 12.f; port[P_OUT1_GAIN] = 6.f; port[P_OUTPUT] = 12.f; port[P_MAGIC] = 100.f;
    for (int r = 0; r < N_ROUTE; r++) { port[P_ROUTE] = (float)r; secs(0.5); CHECK(peak1 <= 1.f && peak2 <= 1.f); }
}

static void tone_page(void)
{
    rig(); secs(0.3); press(P_SW1);
    CHECK(f->tone_row == 0);
    turn(P_ENC1, 1); turn(P_ENC2, 3);                          /* PRSET : charge le préréglage, la voie s'en souvient */
    CHECK(f->lane_preset[0] == 3 && f->lane_what[0] == 3 && port[P_PRESET] == 3.f);
    turn(P_ENC3, 2); CHECK(fabsf(port[P_MAGIC] - (presets[3].v[M_MAGIC] + 4.f)) < 1e-3f);        /* encodeur 3 : MAGIC, toujours */
    turn(P_ENC1, 2); CHECK(f->tone_row == 3);                  /* la première ligne de réglage : BASS */
    { const float before = port[P_BASS]; turn(P_ENC2, 1); CHECK(port[P_BASS] > before); }
    turn(P_ENC1, 40); CHECK(f->tone_row == N_TONE_ROWS - 1);   /* bute en bas */
    turn(P_ENC1, -40); turn(P_ENC2, 1); CHECK(port[P_INPUT] == 2.f);        /* LANE : l'autre voie */
    port[P_ROUTE] = ROUTE_LINK; secs(0.3); turn(P_ENC2, -1);                /* en LINK il n'y a qu'une voie */
    CHECK(port[P_INPUT] == 2.f);
}

static void the_picture(void)
{
    rig(); show(); secs(0.5);
    CHECK(bands >= 8);                                         /* la première image part entière */
    CHECK(count(0, 0, 43, 8) > 200);                           /* la cellule du routage, allumée */
    CHECK(count(40, 14, 40, 13) > 90 && count(40, 35, 40, 13) > 90);        /* les deux voies, cadre épais */
    CHECK(lit(100, 20) && lit(100, 41));                       /* une pointe à chaque sortie */
    port[P_BYPASS] = 1.f; secs(0.3); CHECK(count(40, 14, 40, 13) < 80);     /* hors service : en pointillé */
    port[P_BYPASS] = 0.f; port[P_ROUTE] = ROUTE_SERIES; secs(0.3);
    CHECK(lit(97, 30) && !lit(22, 40));                        /* le fil qui descend vers OUT 2 ; IN 2 sans jauge */
    press(P_SW1); CHECK(count(0, 11, 50, 10) > 300);           /* page TONE : la ligne en main, allumée */
    { int n = 0; for (int x = 0; x < 128; x += 2) n += lit(x, FS_MAGIC_Y - 1); CHECK(n == 64); }  /* le filet au-dessus de MAGIC */
    { const int b = bands; widget_hidden(f, (ALABS_HMI_Widget)1); secs(0.5); CHECK(bands == b); }  /* écran parti : plus rien ne part */

    /* le nom de la page : seize ports, l'onglet monte quand il change, une seconde */
    rig(); show(); secs(0.5);
    { static const char nm[] = "finish"; for (int i = 0; i < 6; i++) port[P_PN1_0 + i] = (float)nm[i]; }
    port[P_PN_SHOW] = 1.f; secs(0.2);
    CHECK(!strcmp(f->scr.tag.name, "FINISH") && f->scr.tag.t > 0.0);
    secs(1.2); CHECK(!(f->scr.tag.t > 0.0));
}

static void favourites(void)
{
    rig(); secs(2.2);                                          /* STORE n'écoute pas pendant les deux premières secondes */
    CHECK(port[P_FAVSTATE] == 0.f);
    port[P_BASS] = 5.f; secs(0.2); port[P_STORE] = 1.f; secs(0.1); port[P_STORE] = 0.f; secs(0.3);
    CHECK(f->fav_used[0] && f->fav[0][M_BASS] == 5.f && port[P_FAVSTATE] == 1.f);
    port[P_BASS] = -3.f; secs(0.3); CHECK(port[P_FAVSTATE] == 2.f);         /* modifié depuis */
    port[P_FAV] = 2.f; secs(0.3); port[P_FAV] = 1.f; secs(0.3);             /* revenir dessus : il se recharge */
    CHECK(fabsf(port[P_BASS] - 5.f) < 1e-4f && f->lane_what[0] == 100);
}

int main(void)
{
    two_pages_two_feet(); route_page(); routings(); never_over_the_ceiling(); tone_page(); the_picture(); favourites();
    CHECK(not_a_number == 0);
    free(f);
    return checks_done("test_finisher");
}
