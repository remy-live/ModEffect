/* dlopen the aarch64 binary under qemu: descriptor, instantiate, run, cleanup */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <lv2/core/lv2.h>
int main(int argc, char **argv) {
    void *h = dlopen(argv[1], RTLD_NOW);
    if (!h) { printf("dlopen failed: %s\n", dlerror()); return 1; }
    LV2_Descriptor_Function f = (LV2_Descriptor_Function)dlsym(h, "lv2_descriptor");
    if (!f) { printf("no lv2_descriptor\n"); return 1; }
    const LV2_Descriptor *d = f(0);
    if (!d) { printf("no descriptor\n"); return 1; }
    printf("URI %s\n", d->URI);
    LV2_Handle p = d->instantiate(d, 48000, "", NULL);
    if (!p) { printf("instantiate failed\n"); return 1; }
    static float in[256], out[256], ctl[256];
    ctl[3] = 1; ctl[8] = 500; ctl[9] = 600; ctl[10] = .5f; ctl[11] = 5000; ctl[14] = .6f; ctl[15] = 4500;
    ctl[17] = .4f; ctl[18] = .5f; ctl[19] = .5f; ctl[20] = 400; ctl[21] = .4f; ctl[22] = .4f; ctl[24] = -90;
    d->connect_port(p, 0, in); d->connect_port(p, 1, out);
    for (int i = 2; i < 135; ++i) d->connect_port(p, i, &ctl[i]);
    d->activate(p);
    for (int i = 0; i < 256; ++i) in[i] = 0.1f * ((i % 64) < 32 ? 1 : -1);
    ctl[4] = 1; ctl[5] = 1; ctl[6] = 1; ctl[7] = 1;
    for (int k = 0; k < 2000; ++k) d->run(p, 256);
    float pk = 0; for (int i = 0; i < 256; ++i) if (out[i] > pk) pk = out[i];
    printf("run ok, peak %.3f\n", pk);
    if (d->extension_data) printf("hmi notif %s\n", d->extension_data("http://moddevices.com/ns/hmi#PluginNotification") ? "present" : "MISSING");
    d->cleanup(p); dlclose(h);
    return 0;
}
