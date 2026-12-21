"""Compile actual worker and Wi-Fi lease bodies with mock I/O."""
from pathlib import Path
root=Path(__file__).resolve().parents[2]
out=root/'.sdk/check/live-tv'
p=(root/'main/mb_tv_port.c').read_text(encoding='utf8')
def part(a,b):return p[p.index(a):p.index(b,p.index(a))]
src=part('enum { TV_PIXELS','static mb_tv_status_t load(')
src+=part('static void fail(','static bool wait_socket(')
src+=part('static void release_slot(','static void destroy(')
src+='''static session_t *open_session(const mb_tv_t *,mb_tv_status_t *);
static void destroy(session_t *);
static bool decode(session_t *,tv_bundle_t *);
'''
src+=p[p.index('void mb_tv_tune('):]
(out/'runtime_under_test.h').write_text(src,encoding='utf8')
wifi=(root/'components/voice_learning/vl_wifi.c').read_text(encoding='utf8')
(out/'lan_under_test.h').write_text(wifi[wifi.index('static atomic_bool tracking,has_ip,connecting;'):],encoding='utf8')
