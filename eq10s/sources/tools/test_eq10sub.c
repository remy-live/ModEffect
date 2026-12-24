/* test_eq10sub -- the edition without footswitches (EQ10 SUB, -DEQ_FEET=0): everything the feet did is
   reachable with the three encoders, nothing is written by just passing over a stop, and the two switch
   cells have given their place to a status line. Same fake host as test_eq10s.c (eq-harness.h).

   gcc -std=gnu99 -O1 -g -fsanitize=address,undefined -Ieq10s.lv2 -DEQ_FEET=0 -DEQ_ID='"eq10sub"' \
       -o /tmp/t tools/test_eq10sub.c -lm && /tmp/t                                                       */
#include "eq-harness.h"

/* with EQ_SHOTS=dir, the screens of this test are left there as .pbm, to be looked at */
static void shot(const char* name)
{
    const char* dir = getenv("EQ_SHOTS");
    char path[256];
    FILE* f;
    if (!dir) return;
    snprintf(path, sizeof path, "%s/%s.pbm", dir, name);
    f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P4\n128 64\n");
    fwrite(S()->cw.cur, 1, 16 * 64, f);
    fclose(f);
}

static int row_lit(int y, int x0, int x1)
{
    int n = 0;
    for (int x = x0; x <= x1; ++x) n += (S()->cw.cur[y * 16 + (x >> 3)] >> (7 - (x & 7))) & 1;
    return n;
}

int main(void)
{
    mkdir("/tmp/eq10s-bench", 0755);
    remove("/tmp/eq10s-bench/eq10sub-memories.bin");
    remove("/tmp/eq10s-bench/eq10s-memories.bin");

    puts("== the ring has the feet's three stops");
    defaults(); open_plugin(1, 1, 48000);
    CHECK(!strcmp(D->URI, "http://moddevices.com/plugins/remy/eq10sub"), "its own URI (%s)", D->URI);
    CHECK(N_POS == N_BANDS + 7, "seventeen stops on encoder 1 (%d)", N_POS);
    go_to(POS_INPUT);
    CHECK(S()->pos == POS_INPUT && S()->in_sel == 0, "INPUT is a stop; arriving changes nothing");
    turn(2, 1);
    CHECK(S()->in_sel == 1 && ports[PORT_INPUT] == 1.f, "encoder 2 to the right: input 2, and the host is told");
    turn(2, 3);
    CHECK(S()->in_sel == 1, "further right stays on input 2");
    turn(2, -1);
    CHECK(S()->in_sel == 0 && ports[PORT_INPUT] == 0.f, "to the left: input 1");

    go_to(POS_EQ);
    CHECK(!S()->bypass, "EQ is a stop; arriving leaves it on");
    turn(2, -1);
    CHECK(S()->bypass == 1 && ports[PORT_BYPASS] == 1.f, "encoder 2 to the left: EQ off");
    turn(2, 1);
    CHECK(S()->bypass == 0 && ports[PORT_BYPASS] == 0.f, "to the right: on again");
    turn(3, 2);
    CHECK(S()->bypass == 0 && S()->pos == POS_EQ, "encoder 3 does nothing there");

    puts("== STORE: choosing where writes nothing; encoder 3 writes");
    go_to(4); turn(2, 30);                                   /* 500 Hz, +3 dB */
    { const float g = S()->live[0].gain_db[4];
      CHECK(g > 2.9f && g < 3.1f, "a curve to keep (+%.1f dB at 500 Hz)", g);
      go_to(POS_STORE);
      CHECK(S()->store_idx == S()->mem, "STORE opens on the memory that plays (%d)", S()->store_idx + 1);
      turn(2, 2);
      CHECK(S()->store_idx == 2 && S()->mem == 0, "encoder 2 chooses memory 3, and loads nothing");
      CHECK(S()->store.mem[2].gain_db[4] == 0.f && S()->live[0].gain_db[4] == g, "nothing written yet, the curve untouched");
      go_to(POS_STORE - 1); go_to(POS_STORE);
      CHECK(S()->store.mem[2].gain_db[4] == 0.f && S()->store.mem[0].gain_db[4] == 0.f, "passing over STORE writes nothing");
      turn(2, 2); turn(3, 1);
      CHECK(S()->store.mem[2].gain_db[4] == g && S()->mem == 2 && ports[PORT_MEMORY] == 2.f, "encoder 3: saved into memory 3, which now plays");
      { FILE* f = fopen("/tmp/eq10s-bench/eq10sub-memories.bin", "rb");
        CHECK(f != NULL, "and written to its own file");
        if (f) fclose(f); } }

    puts("== MEMORY and PRESET, as before; UNDO on encoder 3");
    go_to(POS_MEMORY); turn(2, -2);
    CHECK(S()->mem == 0 && S()->live[0].gain_db[4] == 0.f, "encoder 2 on MEMORY loads at once (memory 1: flat)");
    turn(2, 2);
    CHECK(S()->live[0].gain_db[4] > 2.9f, "and memory 3 gives the curve back");
    go_to(POS_PRESET);
    { const float before = S()->live[0].gain_db[4];
      turn(2, 3);
      CHECK(S()->factory[0] == 3, "encoder 2 on PRESET walks the factory curves");
      turn(3, 1);
      CHECK(S()->live[0].gain_db[4] == before, "encoder 3 there is UNDO: the curve heard on arriving is back"); }
    go_to(POS_MEMORY); turn(3, 1);
    CHECK(S()->editing == 1, "encoder 3 on MEMORY still opens the name");
    for (int k = 0; k < NAME_LEN + 1; ++k) turn(2, 1);
    turn(3, 1);
    CHECK(S()->editing == 0, "CANCEL, by turning, closes it");

    puts("== the feet's ports still answer if somebody assigns them");
    go_to(0);
    tap(1);
    CHECK(S()->in_sel == 1, "switch 1 still changes the input");
    tap(1); tap(2);
    CHECK(S()->bypass == 1, "switch 2 still turns the EQ off");
    tap(2);

    puts("== the whole screen: a status line where the two cells were");
    {
        ALABS_HMI_WidgetArea area = { sizeof(ALABS_HMI_WidgetArea), 128, 64, ALABS_HMI_PixelFormat_Mono1 };
        widget_notif.widget_hidden(H_, (ALABS_HMI_Widget)0x1);
        widget_notif.widget_shown(H_, "screen", (ALABS_HMI_Widget)0x2, &area);
        blocks(40);
        CHECK(row_lit(52, 0, 127) == 128, "the rule is there");
        CHECK(row_lit(53, 0, 127) == 0 && row_lit(54, 0, 127) == 0, "no cell under it: no wall in the middle, nothing lit");
        CHECK(row_lit(58, 0, 30) > 0 && row_lit(58, 95, 127) > 0, "IN n on the left, EQ ON on the right");
        shot("band");
        go_to(POS_MEMORY); blocks(40); shot("memory");
        go_to(POS_STORE); turn(2, 1); blocks(40); shot("store");
        go_to(POS_INPUT); blocks(40); shot("input");
        go_to(POS_PRESET); turn(2, 1); blocks(40); shot("preset");
        go_to(POS_MEMORY); turn(3, 1); blocks(40); shot("rename"); for (int k = 0; k < NAME_LEN + 1; ++k) turn(2, 1); turn(3, 1);
        go_to(POS_EQ); turn(2, -1); blocks(40); shot("eq-off");
        CHECK(row_lit(54, 93, 127) == 35, "EQ OFF is lit: the one to notice");
        turn(2, 1);
    }
    close_plugin();

    puts("== a first start takes EQ10S's memories, and never writes to them");
    {
        Store st; FILE* f;
        defaults(); open_plugin(0, 0, 48000);
        st = S()->store; close_plugin();
        st.mem[5].gain_db[2] = -6.f;
        remove("/tmp/eq10s-bench/eq10sub-memories.bin");
        f = fopen("/tmp/eq10s-bench/eq10s-memories.bin", "wb");
        if (f) { fwrite(&st, 1, sizeof st, f); fclose(f); }
        defaults(); open_plugin(0, 0, 48000);
        CHECK(S()->store.mem[5].gain_db[2] == -6.f, "no file of its own: EQ10S's eight memories are there");
        CHECK(strstr(S()->mem_path, "eq10sub-memories.bin") != NULL, "but what it saves goes to its own file (%s)", S()->mem_path);
        close_plugin();
        remove("/tmp/eq10s-bench/eq10s-memories.bin");
    }

    printf("\n%s (%d failures)\n", fails ? "BENCH FAILED" : "BENCH PASSED", fails);
    return fails ? 1 : 0;
}
