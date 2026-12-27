// Test only: a stand-in for the ALSA sequencer, loaded with LD_PRELOAD into the SSO-25 Standalone
// app, so that its choice of MIDI controllers can be tested on a machine with no MIDI (CI, no
// /dev/snd/seq). It knows only what YUP's Linux MIDI code calls. Fake controllers:
//   FAKEMIDI_INIT="20 0 Name;24 0 Other name"   plugged in from the start (client port name)
//   lines written to the FIFO $FAKEMIDI_CTL (default /tmp/fakemidi.ctl):
//     add <client> <port> <name>      plug a controller in (the app is told, as ALSA does)
//     remove <client> <port>          unplug it
//     note <client> <port> <key> <velocity> [<channel>]   it plays a note (channel 1 unless given); stderr says
//                                                 which open input got it
//     cc <client> <port> <controller> <value> [<channel>]   it moves a controller
// snd_midi_event_* (byte <-> event) stay those of the real libasound.
//   gcc -shared -fPIC -o fake_alsa_seq.so tests/fake_alsa_seq.c -lpthread
#define _GNU_SOURCE
#include <alsa/asoundlib.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

typedef struct { int client; int port; char name[64]; int present; } Dev;
static Dev devs[32]; static int ndevs;
typedef struct { int localPort; int client; int port; } Conn;
static Conn conns[64]; static int nconns;
static int nextLocalPort = 0;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static int pipefd[2] = {-1,-1};
static snd_seq_event_t queue[4096]; static int qhead, qtail;
static int fakeHandle;

typedef struct { int client; int numPorts; } CInfo;
typedef struct { int client; int port; char name[64]; unsigned caps; } PInfo;

size_t snd_seq_client_info_sizeof(void) { return 256; }
size_t snd_seq_port_info_sizeof(void) { return 256; }
size_t snd_seq_system_info_sizeof(void) { return 256; }

static void push (snd_seq_event_t ev) {
    queue[qtail % 4096] = ev; qtail++;
    char c = 1; if (write (pipefd[1], &c, 1) < 0) {}
}

static void* control (void* unused) {
    (void) unused;
    const char* path = getenv ("FAKEMIDI_CTL") ? getenv ("FAKEMIDI_CTL") : "/tmp/fakemidi.ctl";
    mkfifo (path, 0666);
    for (;;) {
        FILE* f = fopen (path, "r");
        if (!f) { sleep (1); continue; }
        char line[256];
        while (fgets (line, sizeof line, f)) {
            int c, p, a, b, h = 0; char name[64];
            pthread_mutex_lock (&mu);
            snd_seq_event_t ev; memset (&ev, 0, sizeof ev);
            if (sscanf (line, "add %d %d %63[^\n]", &c, &p, name) == 3) {
                int i; for (i = 0; i < ndevs; ++i) if (devs[i].client == c && devs[i].port == p) break;
                if (i == ndevs) ndevs++;
                devs[i].client = c; devs[i].port = p; strcpy (devs[i].name, name); devs[i].present = 1;
                ev.type = SND_SEQ_EVENT_PORT_START; ev.data.addr.client = c; ev.data.addr.port = p; push (ev);
            } else if (sscanf (line, "remove %d %d", &c, &p) == 2) {
                for (int i = 0; i < ndevs; ++i) if (devs[i].client == c && devs[i].port == p) devs[i].present = 0;
                for (int i = 0; i < nconns; ++i) if (conns[i].client == c && conns[i].port == p) conns[i].client = -1;
                ev.type = SND_SEQ_EVENT_PORT_EXIT; ev.data.addr.client = c; ev.data.addr.port = p; push (ev);
            } else if ((h = 1, sscanf (line, "cc %d %d %d %d %d", &c, &p, &a, &b, &h) >= 4)) {
                for (int i = 0; i < nconns; ++i) if (conns[i].client == c && conns[i].port == p) {
                    snd_seq_event_t n; memset (&n, 0, sizeof n);
                    n.type = SND_SEQ_EVENT_CONTROLLER;
                    n.source.client = c; n.source.port = p; n.dest.client = 128; n.dest.port = conns[i].localPort;
                    n.data.control.channel = h - 1; n.data.control.param = a; n.data.control.value = b;
                    push (n);
                }
            } else if ((h = 1, sscanf (line, "note %d %d %d %d %d", &c, &p, &a, &b, &h) >= 4)) {
                for (int i = 0; i < nconns; ++i) if (conns[i].client == c && conns[i].port == p) {
                    snd_seq_event_t n; memset (&n, 0, sizeof n);
                    n.type = b > 0 ? SND_SEQ_EVENT_NOTEON : SND_SEQ_EVENT_NOTEOFF;
                    n.source.client = c; n.source.port = p; n.dest.client = 128; n.dest.port = conns[i].localPort;
                    n.data.note.channel = h - 1; n.data.note.note = a; n.data.note.velocity = b;
                    push (n);
                    fprintf (stderr, "fakemidi: note %d from %d:%d delivered to local port %d\n", a, c, p, conns[i].localPort);
                }
            }
            pthread_mutex_unlock (&mu);
        }
        fclose (f);
    }
    return NULL;
}

int snd_seq_open (snd_seq_t** h, const char* n, int s, int m) {
    (void) n; (void) s; (void) m;
    if (pipefd[0] < 0) {
        if (pipe (pipefd) < 0) return -1;
        const char* init = getenv ("FAKEMIDI_INIT"); // "client port name;client port name"
        if (init) { char buf[1024]; strncpy (buf, init, 1023); buf[1023] = 0; char* save = 0;
            for (char* tok = strtok_r (buf, ";", &save); tok; tok = strtok_r (0, ";", &save)) {
                Dev* d = &devs[ndevs]; if (sscanf (tok, "%d %d %63[^;]", &d->client, &d->port, d->name) == 3) { d->present = 1; ndevs++; } } }
        pthread_t t; pthread_create (&t, NULL, control, NULL);
    }
    *h = (snd_seq_t*) &fakeHandle; return 0;
}
int snd_seq_close (snd_seq_t* h) { (void) h; return 0; }
int snd_seq_nonblock (snd_seq_t* h, int n) { (void) h; (void) n; return 0; }
int snd_seq_set_client_name (snd_seq_t* h, const char* n) { (void) h; (void) n; return 0; }
int snd_seq_client_id (snd_seq_t* h) { (void) h; return 128; }
int snd_seq_create_simple_port (snd_seq_t* h, const char* n, unsigned c, unsigned t) { (void) h; (void) n; (void) c; (void) t; pthread_mutex_lock (&mu); int p = nextLocalPort++; pthread_mutex_unlock (&mu); return p; }
int snd_seq_delete_simple_port (snd_seq_t* h, int p) {
    (void) h; pthread_mutex_lock (&mu);
    for (int i = 0; i < nconns; ++i) if (conns[i].localPort == p) conns[i].client = -1;
    pthread_mutex_unlock (&mu); return 0;
}
int snd_seq_connect_from (snd_seq_t* h, int my, int c, int p) {
    (void) h; pthread_mutex_lock (&mu);
    if (c != 0) { conns[nconns].localPort = my; conns[nconns].client = c; conns[nconns].port = p; nconns++; fprintf (stderr, "fakemidi: local port %d connected from %d:%d\n", my, c, p); }
    pthread_mutex_unlock (&mu); return 0;
}
int snd_seq_connect_to (snd_seq_t* h, int my, int c, int p) { (void) h; (void) my; (void) c; (void) p; return 0; }
int snd_seq_disconnect_from (snd_seq_t* h, int my, int c, int p) { (void) h; (void) my; (void) c; (void) p; return 0; }
int snd_seq_system_info (snd_seq_t* h, snd_seq_system_info_t* i) { (void) h; pthread_mutex_lock (&mu); int n = 0; for (int k = 0; k < ndevs; ++k) n += devs[k].present; *(int*) i = n; pthread_mutex_unlock (&mu); return 0; }
int snd_seq_system_info_get_cur_clients (const snd_seq_system_info_t* i) { return *(const int*) i; }
int snd_seq_query_next_client (snd_seq_t* h, snd_seq_client_info_t* ci) {
    (void) h; CInfo* c = (CInfo*) ci; int best = -1;
    pthread_mutex_lock (&mu);
    for (int k = 0; k < ndevs; ++k) if (devs[k].present && devs[k].client > c->client && (best < 0 || devs[k].client < devs[best].client)) best = k;
    int r = -1; if (best >= 0) { c->client = devs[best].client; c->numPorts = 1; r = 0; }
    pthread_mutex_unlock (&mu); return r;
}
int snd_seq_client_info_get_client (const snd_seq_client_info_t* ci) { return ((const CInfo*) ci)->client; }
int snd_seq_client_info_get_num_ports (const snd_seq_client_info_t* ci) { return ((const CInfo*) ci)->numPorts; }
void snd_seq_port_info_set_client (snd_seq_port_info_t* pi, int c) { ((PInfo*) pi)->client = c; }
void snd_seq_port_info_set_port (snd_seq_port_info_t* pi, int p) { ((PInfo*) pi)->port = p; }
int snd_seq_query_next_port (snd_seq_t* h, snd_seq_port_info_t* pi) {
    (void) h; PInfo* p = (PInfo*) pi; int r = -1;
    pthread_mutex_lock (&mu);
    for (int k = 0; k < ndevs; ++k) if (devs[k].present && devs[k].client == p->client && devs[k].port > p->port) {
        p->port = devs[k].port; strcpy (p->name, devs[k].name); p->caps = SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ; r = 0; break; }
    pthread_mutex_unlock (&mu); return r;
}
unsigned int snd_seq_port_info_get_capability (const snd_seq_port_info_t* pi) { return ((const PInfo*) pi)->caps; }
const char* snd_seq_port_info_get_name (const snd_seq_port_info_t* pi) { return ((const PInfo*) pi)->name; }
int snd_seq_port_info_get_port (const snd_seq_port_info_t* pi) { return ((const PInfo*) pi)->port; }
int snd_seq_poll_descriptors_count (snd_seq_t* h, short e) { (void) h; (void) e; return 1; }
int snd_seq_poll_descriptors (snd_seq_t* h, struct pollfd* p, unsigned int n, short e) { (void) h; (void) n; p[0].fd = pipefd[0]; p[0].events = e; p[0].revents = 0; return 1; }
int snd_seq_event_input (snd_seq_t* h, snd_seq_event_t** ev) {
    (void) h; char c; if (read (pipefd[0], &c, 1) != 1) return -11;
    pthread_mutex_lock (&mu);
    if (qhead == qtail) { pthread_mutex_unlock (&mu); return -11; }
    snd_seq_event_t* e = malloc (sizeof *e); *e = queue[qhead % 4096]; qhead++;
    pthread_mutex_unlock (&mu); *ev = e; return 1;
}
int snd_seq_event_input_pending (snd_seq_t* h, int f) { (void) h; (void) f; pthread_mutex_lock (&mu); int n = qtail - qhead; pthread_mutex_unlock (&mu); return n; }
int snd_seq_free_event (snd_seq_event_t* ev) { free (ev); return 0; }
int snd_seq_event_output_direct (snd_seq_t* h, snd_seq_event_t* ev) { (void) h; (void) ev; return 0; }
