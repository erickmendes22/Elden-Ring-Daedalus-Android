"""Exercise the launch preference, activity transitions and KGSL ABI without a phone."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / 'android/scripts/g2/game_app'


def test_turbo():
    launcher = (APP / 'Launcher.java').read_text()
    activity = (APP / 'GameActivity.java').read_text()
    assert launcher.index('playButton = primaryButton') < launcher.index('"er_gpu_turbo", false') < launcher.index('button(games,"Choose game folder"')
    for key in ('er_ready_phases', 'er_instances239'):
        assert key not in launcher + activity
    for key in ('BB_ELDEN_READY', 'BB_ELDEN_INSTANCE239'):
        assert f'Os.setenv("{key}","0",true)' in activity
    for key in ('er_pair_timings', 'er_timing239'):
        assert key in launcher
    methods = activity[activity.index('    private boolean resumed,'):activity.index('    @Override protected void onDestroy')]
    java = """
class Turbo {
    boolean gameReady, pref, finishing;
    int error;
    String calls = "";
    Turbo getSharedPreferences(String name, int mode) {return this;}
    boolean getBoolean(String key, boolean def) {assert key.equals("er_gpu_turbo") && !def; return pref;}
    boolean isFinishing() {return finishing;}
    int setGpuTurbo(boolean on) {calls += on ? "+" : "-"; return error;}
    static class LogExport {static void note(Turbo t, String s) {}}
    static class android {static class util {static class Log {
        static void w(String tag, String s, Throwable e) {throw new AssertionError(e);}
    }}}
    """ + methods.replace('System.loadLibrary("bbprepare");', '') + """
    public static void main(String[] args) {
        Turbo t = new Turbo();
        t.resumed = true; t.updateGpuTurbo();
        t.gameReady = true; t.updateGpuTurbo();
        assert t.calls.isEmpty();
        t.pref = true; t.gameReady = false; t.updateGpuTurbo();
        assert t.calls.isEmpty();
        t.gameReady = true; t.error = 13; t.updateGpuTurbo();
        t.releaseGpuTurbo(); assert t.calls.equals("+") && !t.turboActive;
        t.resumed = true; t.error = 0; t.updateGpuTurbo(); t.updateGpuTurbo();
        t.releaseGpuTurbo(); t.releaseGpuTurbo(); assert t.calls.equals("++-");
        t.resumed = true; t.updateGpuTurbo(); t.error = 1; t.releaseGpuTurbo();
        assert t.turboActive;
        t.error = 0; t.releaseGpuTurbo(); assert t.calls.equals("++-+--") && !t.turboActive;
    }
}
"""
    native = (ROOT / 'src/game_prepare_jni.c').read_text()
    c = """
#include <assert.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <errno.h>
#include <stddef.h>
#include <string.h>
typedef int JNIEnv, jclass, jboolean, jint;
#define JNIEXPORT
#define JNICALL
static int value, err, closed, tries;
""" + next(line for line in native.splitlines() if line.startswith('struct daedalus_kgsl_property')) + """
static int mock_open(const char *p,int flags) {
    assert(!strcmp(p,"/dev/kgsl-3d0") && flags==(O_RDWR|O_CLOEXEC));
    if(err==ENOENT){errno=err;return -1;} return 3;
}
static int mock_ioctl(int fd, unsigned long code, struct daedalus_kgsl_property *p) {
    assert(fd==3 && code==0x40180932 && p->type==14 && p->sizebytes==4);
    value=*(unsigned int*)p->value;
    if(!tries++){errno=EINTR;return -1;}
    errno=err;return err?-1:0;
}
#define open mock_open
#define ioctl mock_ioctl
#define close(fd) (++closed, errno=0)
#define turbo(on) Java_com_daedalus_eldenring_GameActivity_setGpuTurbo(NULL,0,on)
""" + native[native.index('JNIEXPORT jint JNICALL Java_com_daedalus_eldenring_GameActivity_setGpuTurbo'):].split('\n}',1)[0] + """
}
int main(void) {
    assert(turbo(1)==0 && value==0 && closed==1 && tries==2);
    assert(turbo(0)==0 && value==1 && closed==2);
    err=EPERM; assert(turbo(1)==EPERM && closed==3);
    err=ENOENT; assert(turbo(1)==ENOENT && closed==3);
}
"""
    with tempfile.TemporaryDirectory() as tmp:
        (Path(tmp) / 'Turbo.java').write_text(java)
        subprocess.run(['javac', 'Turbo.java'], cwd=tmp, check=True)
        subprocess.run(['java', '-ea', 'Turbo'], cwd=tmp, check=True)
        subprocess.run(['cc', '-x', 'c', '-', '-o', 'kgsl'], input=c, text=True, cwd=tmp, check=True)
        subprocess.run(['./kgsl'], cwd=tmp, check=True)


if __name__ == '__main__':
    test_turbo()
