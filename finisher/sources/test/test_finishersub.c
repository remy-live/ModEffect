/* test_finishersub.c — Finisher Sub (-DFIN_FEET=0) : l'édition sans pieds, pour une sous-page.
   Tout ce que faisaient les deux pieds se fait aux trois encodeurs ; l'encodeur 1 parcourt un seul anneau
   (ROUTE, IN 1, IN 2, OUT 1, OUT 2, MATCH, puis les lignes de TONE), passer sur un arrêt n'écrit rien, et
   la bande des deux pieds a laissé la place à une ligne d'état. Même hôte que test_finisher.c. */
#include "fin-harness.h"
#include <sys/stat.h>
#include <unistd.h>

static void go(int pos) { turn(P_ENC1, pos - f->sub_pos); }

static void one_ring(void)
{
    rig(); show(); secs(0.3);
    CHECK(!strcmp(desc.URI, "http://moddevices.com/plugins/remy/finishersub"));
    CHECK(N_TONE_ROWS == 20 && N_SUB_POS == 26);
    CHECK(f->sub_pos == SP_ROUTING && f->page == PAGE_ROUTE);
    turn(P_ENC1, -3); CHECK(f->sub_pos == 0);                                   /* l'anneau bute, il ne boucle pas */
    go(SP_MATCH); CHECK(f->page == PAGE_ROUTE && f->jack == -1);
    turn(P_ENC1, 1); CHECK(f->sub_pos == SP_TONE && f->page == PAGE_TONE && f->tone_row == 0);   /* un cran de plus : TONE */
    turn(P_ENC1, 40); CHECK(f->sub_pos == N_SUB_POS - 1 && f->tone_row == N_TONE_ROWS - 1);
    go(SP_IN2); CHECK(f->page == PAGE_ROUTE && f->jack == 1);
}

static void route_stops(void)
{
    rig(); show(); secs(0.3);
    turn(P_ENC2, 1); CHECK(f->route == 1 && port[P_ROUTE] == 1.f);              /* ROUTE : l'encodeur 2 change le routage */
    { const float magic = port[P_MAGIC]; turn(P_ENC3, 3); CHECK(port[P_MAGIC] == magic && f->route == 1); }   /* le 3 n'y fait rien */
    turn(P_ENC2, -1); CHECK(f->route == 0);
    go(SP_OUT1); turn(P_ENC2, 3);
    CHECK(f->jack == 2 && fabsf(port[P_OUT1_GAIN] - 1.5f) < 1e-4f && f->route == 0);   /* OUT 1 : son niveau, par demi-dB */
    go(SP_IN1); turn(P_ENC2, -2); CHECK(fabsf(port[P_IN1_GAIN] + 1.f) < 1e-4f);
    go(SP_MATCH);
    CHECK(!f->match);                                                          /* y arriver ne change rien */
    turn(P_ENC2, 1); CHECK(f->match && port[P_MATCH] == 1.f);                   /* à droite : ON */
    turn(P_ENC2, 2); CHECK(f->match);
    turn(P_ENC2, -1); CHECK(!f->match && port[P_MATCH] == 0.f);                 /* à gauche : OFF */
}

static void tone_rows_and_store(void)
{
    rig(); show(); secs(2.2);
    go(SP_TONE + ROW_ITEMS);                                                   /* BASS, la première ligne de réglage */
    turn(P_ENC2, 4);
    const float bass = port[P_BASS];
    CHECK(bass > 0.f && f->ch[0].internal[M_BASS] == bass);
    turn(P_ENC3, 2); CHECK(port[P_MAGIC] > 0.f);                                /* le 3 : MAGIC, comme avec les pieds */
    go(SP_TONE + ROW_STORE);
    CHECK(f->store_idx == f->lane_fav[0] && !f->fav_used[0]);                   /* STORE s'ouvre sur le favori en main */
    turn(P_ENC2, 2);
    CHECK(f->store_idx == 2 && !f->fav_used[2] && port[P_BASS] == bass && port[P_FAV] == 1.f);   /* choisir où : rien chargé, rien écrit */
    go(SP_TONE + ROW_STORE + 1); go(SP_TONE + ROW_STORE - 1); go(SP_TONE + ROW_STORE);
    CHECK(!f->fav_used[0] && !f->fav_used[2]);                                  /* passer dessus n'écrit rien */
    { const float magic = port[P_MAGIC];
      turn(P_ENC2, 2); turn(P_ENC3, 1);
      CHECK(f->fav_used[2] && f->fav[2][M_BASS] == bass);                       /* le 3 sur STORE : écrit */
      CHECK(port[P_MAGIC] == magic);                                            /* ... et ne touche pas à MAGIC */
      CHECK(port[P_FAV] == 3.f && f->lane_what[0] == 102 && port[P_FAVSTATE] == 1.f); }   /* le favori écrit est celui de la voie */
    go(SP_TONE + 2); turn(P_ENC2, -2);                                          /* FAV 1 : vide, rien ne se charge */
    CHECK(f->lane_fav[0] == 0 && port[P_BASS] == bass);
    port[P_BASS] = -6.f; secs(0.3);
    turn(P_ENC2, 2);                                                           /* FAV 3 : il se recharge */
    CHECK(fabsf(port[P_BASS] - bass) < 1e-4f);
}

static void assigned_feet_still_answer(void)
{
    rig(); show(); secs(0.3);
    press(P_SW2); CHECK(f->match);                                              /* le port du pied 2 est toujours MATCH */
    press(P_SW2); CHECK(!f->match);
    press(P_SW1); CHECK(f->sub_pos == SP_TONE);                                 /* celui du pied 1 saute à l'autre groupe */
    press(P_SW1); CHECK(f->sub_pos == SP_ROUTING);
}

static void the_picture(void)
{
    rig(); show(); secs(0.5);
    CHECK(count(0, SK_FOOT_Y, 128, 1) == 128);                                  /* la règle */
    CHECK(count(0, SK_FOOT_Y + 1, 128, 1) == 0 && lit(63, 58) + lit(63, 60) + lit(63, 62) == 0);   /* pas de case, pas de mur */
    CHECK(count(0, 55, 40, 8) > 0 && count(80, 53, 48, 11) == 0);               /* le routage à gauche ; à droite rien : MATCH est coupé */
    shot("route");
    go(SP_IN2); secs(0.3); shot("in2");
    go(SP_MATCH); turn(P_ENC2, 1); secs(0.3);
    CHECK(count(98, SK_FOOT_Y + 2, 30, 10) > 200);                              /* MATCH en service : écrit, allumé */
    shot("match");
    turn(P_ENC2, -1);
    go(SP_TONE + 1); turn(P_ENC2, 2); secs(0.3); shot("preset");
    go(SP_TONE + ROW_STORE); turn(P_ENC2, 3); secs(0.3); shot("store");
    turn(P_ENC3, 1); secs(0.1); shot("saved");
    secs(2.0); shot("stored");
    go(SP_TONE + ROW_ITEMS + 1); turn(P_ENC2, -5); secs(0.3); shot("mid");
    CHECK(bands > 0);
}

static void first_start_takes_finishers_favourites(void)
{
    char dir[] = "/tmp/fin-sub-XXXXXX", a[300], b[300], file[320];
    FILE *fp;
    if (!mkdtemp(dir)) { CHECK(0); return; }
    snprintf(a, sizeof a, "%s/finisher.lv2", dir); snprintf(b, sizeof b, "%s/finishersub.lv2", dir);
    mkdir(a, 0755); mkdir(b, 0755);
    /* les favoris de Finisher : le 6 porte BASS à -4 */
    rig_path = NULL; rig(); secs(0.2);
    f->fav[5][M_BASS] = -4.f; f->fav_used[5] = 1;
    { FavHeader hd = { FAV_MAGIC, 1, N_FAVS, N_MIRROR }; float buf[N_FAVS * N_MIRROR + N_FAVS];
      fav_serialize(f, buf);
      snprintf(file, sizeof file, "%s/finisher-favs.bin", a);
      fp = fopen(file, "wb"); if (fp) { fwrite(&hd, sizeof hd, 1, fp); fwrite(buf, sizeof buf, 1, fp); fclose(fp); } }
    rig_path = b; rig(); show(); secs(2.2);
    CHECK(f->fav_used[5] && f->fav[5][M_BASS] == -4.f);                         /* pas de fichier à lui : ceux de Finisher sont là */
    go(SP_TONE + ROW_STORE); turn(P_ENC3, 1);                                   /* il range un favori : dans son fichier à lui */
    snprintf(file, sizeof file, "%s/finishersub-favs.bin", b);
    CHECK(access(file, R_OK) == 0);
    { struct stat st; snprintf(file, sizeof file, "%s/finisher-favs.bin", a);
      CHECK(stat(file, &st) == 0 && st.st_size == (off_t)(sizeof(FavHeader) + sizeof(float) * (N_FAVS * N_MIRROR + N_FAVS))); }
    rig_path = b; rig(); secs(0.2);
    CHECK(f->fav_used[0] && f->fav_used[5]);                                    /* et au démarrage suivant c'est le sien qu'il lit */
    rig_path = NULL;
    snprintf(file, sizeof file, "rm -rf %s", dir); if (system(file)) { }
}

int main(void)
{
    one_ring();
    route_stops();
    tone_rows_and_store();
    assigned_feet_still_answer();
    the_picture();
    first_start_takes_finishers_favourites();
    CHECK(not_a_number == 0);
    if (f) { free(f); f = NULL; }
    return checks_done("test_finishersub");
}
