package com.daedalus.eldenring;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;
import android.system.Os;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import org.libsdl.app.SDLActivity;

/** Runs Elden Ring with the arguments written by Launcher. */
public class GameActivity extends SDLActivity {
    @Override protected void attachBaseContext(android.content.Context base) {super.attachBaseContext(AppLanguage.attach(base));}
    private boolean gameReady;
    private final EldenCpuMonitor monitor=new EldenCpuMonitor();
    private boolean nativeLibrariesLoaded;
    private void gameState(boolean loading,int mode) {
        if(android.os.Build.VERSION.SDK_INT>=33)try{
            android.app.GameManager manager=getSystemService(android.app.GameManager.class);
            if(manager!=null)manager.setGameState(new android.app.GameState(loading,mode));
        }catch(RuntimeException ignored){}
    }
    private static native int setGpuTurbo(boolean enabled);
    private boolean resumed, turboActive;

    // UI thread only. The first presented frame signals that loading has finished.
    private void updateGpuTurbo() {
        boolean requested = resumed && gameReady && !isFinishing()
            && getSharedPreferences("launcher", 0).getBoolean("er_gpu_turbo", false);
        if (requested == turboActive) return;
        try {
            System.loadLibrary("bbprepare");
            int error = setGpuTurbo(requested);
            if (error == 0) turboActive = requested;
            LogExport.note(this, "GPU Turbo requested=" + requested + " KGSL errno=" + error + "\n");
        } catch (LinkageError | RuntimeException e) {
            android.util.Log.w("EldenRing", "GPU Turbo unavailable", e);
        }
    }

    private void releaseGpuTurbo() {
        resumed = false;
        updateGpuTurbo();
    }

    @Override protected void onDestroy() {
        releaseGpuTurbo();
        super.onDestroy();
    }

    public void gameStarted(){runOnUiThread(()->{gameReady=true;updateGpuTurbo();gameState(false,android.app.GameState.MODE_GAMEPLAY_INTERRUPTIBLE);});}
    @Override protected void onPause(){releaseGpuTurbo();monitor.stop();gameState(false,android.app.GameState.MODE_NONE);super.onPause();}
    private final List<String> bootArgs = new ArrayList<>();

    public void exportLogToFolder() { runOnUiThread(()->LogExport.pick(this)); }
    public void returnToLauncher() {
        runOnUiThread(()->{
            releaseGpuTurbo();
            monitor.stop();
            Intent i=new Intent(this,Restart.class);
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            i.putExtra("pid",Process.myPid());
            i.putExtra("return_launcher",true);
            startActivity(i);
        });
    }
    public void quitGame() { runOnUiThread(()->{ releaseGpuTurbo(); finishAndRemoveTask(); new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(()->android.os.Process.killProcess(android.os.Process.myPid()),200); }); }
    @Override protected void onActivityResult(int request,int result,Intent data) {
        if (!LogExport.result(this,request,result,data)) super.onActivityResult(request,result,data);
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        updateGpuTurbo();
        // Reserve only the middle of the left edge for the drawer.
        android.view.View decor = getWindow().getDecorView();
        decor.removeOnLayoutChangeListener(edgeLayout);
        decor.addOnLayoutChangeListener(edgeLayout);
        reserveEdge(decor);
        monitor.start(this,"Game FEX",null);
        gameState(!gameReady,android.app.GameState.MODE_GAMEPLAY_INTERRUPTIBLE);
        setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        getWindow().getDecorView().setSystemUiVisibility(
            android.view.View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY |
            android.view.View.SYSTEM_UI_FLAG_FULLSCREEN |
            android.view.View.SYSTEM_UI_FLAG_HIDE_NAVIGATION |
            android.view.View.SYSTEM_UI_FLAG_LAYOUT_STABLE |
            android.view.View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN |
            android.view.View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    private final android.view.View.OnLayoutChangeListener edgeLayout =
        (v,l,t,r,b,oldL,oldT,oldR,oldB) -> reserveEdge(v);

    private void reserveEdge(android.view.View view) {
        int w = view.getWidth(), h = view.getHeight();
        if (w <= 0 || h <= 0) return;
        int half = Math.min(h / 2, Math.round(90 * getResources().getDisplayMetrics().density));
        view.setSystemGestureExclusionRects(java.util.Collections.singletonList(
            new android.graphics.Rect(0, h / 2 - half, Math.round(w * .06f), h / 2 + half)));
    }

    private File dir() {
        File d = getExternalFilesDir(null);
        return d != null ? d : getFilesDir();
    }

    /** The trimmed non-empty lines of a file (# comments left out if asked); none if it is missing. */
    private static List<String> lines(File f, boolean comments) {
        List<String> out = new ArrayList<>();
        try (BufferedReader r = new BufferedReader(new FileReader(f))) {
            for (String line; (line = r.readLine()) != null;) {
                line = line.trim();
                if (!line.isEmpty() && !(comments && line.startsWith("#"))) out.add(line);
            }
        } catch (IOException e) {
            // missing
        }
        return out;
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        if (savedInstanceState == null) LogExport.start(this);
        try {
            createGame(savedInstanceState);
            if (nativeLibrariesLoaded && mBrokenLibraries) {
                LogExport.startupFailure(this, "Checking SDL version",
                    new IllegalStateException("SDL native version " + nativeGetVersion()
                        + " does not match the Java bindings."));
            }
        } catch (LinkageError | RuntimeException failure) {
            LogExport.startupFailure(this, "Starting the game activity", failure);
            throw failure;
        }
    }

    private void createGame(Bundle savedInstanceState) {
        String d = dir().getAbsolutePath();
        new File(d, "user").mkdirs();
        new File(d, "home/.local/share").mkdirs();
        // A pending sceSystemServiceLoadExec: the executable to boot and its guest arguments.
        File loadexec = new File(d, "loadexec.txt");
        List<String> guest = lines(loadexec, false);
        List<String> selectedArgs = lines(new File(d, "args.txt"), true);
        final String game = "elden-ring";
        if (!guest.isEmpty()) {
            loadexec.renameTo(new File(d, "loadexec-last.txt"));
            bootArgs.addAll(lines(new File(d, "args-elden-ring.txt"), true));
            try (FileWriter w = new FileWriter(new File(d, "guest-argv.txt"))) {
                for (String a : guest) w.write(a + "\n");
            } catch (IOException e) {
                throw new RuntimeException(e);
            }
        }
        if (bootArgs.isEmpty()) bootArgs.addAll(selectedArgs);
        // Old or incomplete argument files must go through the launcher again.
        int profileIndex = bootArgs.indexOf("--game-profile");
        if (profileIndex < 1 || profileIndex != bootArgs.lastIndexOf("--game-profile") ||
            profileIndex + 1 >= bootArgs.size() || !game.equals(bootArgs.get(profileIndex + 1))) {
            bootArgs.clear();
            // Never configured: the launcher finds the game, prepares its files and writes the
            // arguments. SDL starts the game only once the activity resumes, which it will not.
            super.onCreate(savedInstanceState);
            startActivity(new Intent(this, Launcher.class));
            finish();
            return;
        }
        if (!guest.isEmpty()) {
            bootArgs.add("--guest-argv");
            bootArgs.add(d + "/guest-argv.txt");
        }
        try {
            // The renderer keeps its pipeline cache and settings under $HOME (shadPS4 path_util).
            Os.setenv("HOME", d + "/home", true);
            Os.setenv("XDG_DATA_HOME", d + "/home/.local/share", true);
            Os.setenv("BB_CONFIG", d + "/bbport.ini", true);
            Os.setenv("BB_UI_LANGUAGE",AppLanguage.code(),true);
            // Extracted native libraries: hook libraries and custom Vulkan drivers for
            // libadrenotools (BB_VK_DRIVER=libvulkan_freedreno.so selects Turnip).
            Os.setenv("BB_NATIVE_LIB_DIR", getApplicationInfo().nativeLibraryDir, true);
            // sceSystemServiceLoadExec writes its request here (runtime_services.c).
            Os.setenv("BB_LOADEXEC_FILE", d + "/loadexec.txt", true);
            // A memory peek for a hung game (src/probe.c: lines "<address> <length>" moved into
            // the file; the bytes come back in peek.txt.out). A thread polls for the file.
            Os.setenv("BB_PEEK_FILE", d + "/peek.txt", false);
            // files/env.txt: extra environment (KEY=VALUE per line), e.g. BB_DUMP_SHADERS=1; then
            // Apply the Elden Ring overrides last.
            for (String name : new String[] {"env.txt", "env-" + game + ".txt"}) {
                for (String line : lines(new File(d, name), true)) {
                    int eq = line.indexOf('=');
                    if (line.startsWith("-")) Os.unsetenv(line.substring(1));
                    else if (eq > 0) Os.setenv(line.substring(0, eq), line.substring(eq + 1), true);
                }
            }
            // The selected locale must reach Orbis, not just Android/ImGui. Set after
            // old per-game environment files so their stale defaults cannot force English.
            Os.setenv("BB_LANGUAGE",Integer.toString(GameLanguage.id(AppLanguage.code(),android.content.res.Resources.getSystem().getConfiguration().getLocales().get(0))),true);
            if (game.equals("elden-ring")) {
                // Keep save selection independent of the 0.2.33 CPU paths.
                List<String> versions = lines(new File(d, "elden-version.txt"), false);
                if (versions.size() != 1 || !("Elden Ring Gr 1.0.0".equals(versions.get(0)) ||
                        "Elden Ring Gr 1.17.0".equals(versions.get(0)))) {
                    throw new IllegalStateException("Prepare Elden Ring again before starting");
                }
                boolean baseGame = "Elden Ring Gr 1.0.0".equals(versions.get(0));
                // VideoOut already accepts immediate flips with a frame limit. A stale
                // uncapped preference instead multiplies guest vblank events by eight.
                // Only the presentation surface requests high refresh. Keep game time at 60 Hz.
                try {
                    android.view.Display display=getWindowManager().getDefaultDisplay();
                    android.view.Display.Mode current=display.getMode();
                    float hz=current.getRefreshRate();
                    for(android.view.Display.Mode mode:display.getSupportedModes())
                        if(mode.getPhysicalWidth()==current.getPhysicalWidth() &&
                           mode.getPhysicalHeight()==current.getPhysicalHeight())
                            hz=Math.max(hz,mode.getRefreshRate());
                    Os.setenv("BB_ER_DISPLAY_HZ",Integer.toString(Math.round(hz)),true);
                } catch(RuntimeException ignored) {}
                Os.setenv("BB_VBLANK_HZ","60",true);
                Os.setenv("BB_FPS_LIMIT","60",true);
                Os.unsetenv("BB_ELDEN_ADAPTIVE_AFFINITY");
                Os.setenv("BB_ELDEN_SAVE_100", baseGame ? "1" : "0", true);
                Os.setenv("BB_ELDEN_PIPE_PARK", "0", true);
                // Apply after environment overrides, including on activity recreation.
                Os.setenv("FEX_TSOENABLED", "0", true);
                LogExport.note(this, "Elden FEX TSO requested=OFF\n");
                final android.content.SharedPreferences opts155 = getSharedPreferences("launcher",0);
                boolean diag155 = opts155.getBoolean("er_diag155",false);
                boolean diagnostics = diag155 || opts155.getBoolean("er_pair_timings",false);
                boolean sh155 = true;
                boolean feed155 = baseGame;
                boolean water155 = true;
                boolean tu155 = true;
                Os.setenv("BB_ER155_DIAG",diag155?"1":"0",true);
                Os.setenv("BB_ER155_FEED",feed155?"1":"0",true);
                Os.setenv("BB_ER150_VRS_WATER",water155?"1":"0",true);
                Os.setenv("BB_ER150_SINGLE_SAMPLE_FOLD",sh155?"1":"0",true);
                Os.setenv("BB_ER151_SSBO_ADDR",sh155?"1":"0",true);
                Os.setenv("BB_ER152_NATIVE_FRAGCOORD",sh155?"1":"0",true);
                if(tu155) Os.setenv("TU_AUTOTUNE_ALGO","profiled",true);
                else Os.unsetenv("TU_AUTOTUNE_ALGO");
                LogExport.note(this,"ER155 diag="+diag155+" feed="+feed155+" shaders="+sh155+" water="+water155+" profiled="+tu155+"\n");
                Os.setenv("BB_ELDEN_LIGHT_PROFILE",diagnostics?"0":"1",true);
                Os.setenv("BB_ELDEN_AB216",diagnostics?"1":"0",true);
                // Restore 0.2.38 submission boundaries on Gr 1.00. A speculative
                // first flush can consume the only feed before the main G-buffer.
                Os.setenv("BB_ELDEN_EMPTY239",baseGame?"0":"1",true);
                // Retired experiments stay off even on upgrades with old preferences.
                Os.setenv("BB_ELDEN_READY","0",true);
                Os.setenv("BB_ELDEN_FAULT239",baseGame?"0":"1",true);
                Os.setenv("BB_ELDEN_INSTANCE239","0",true);
                boolean directCopy = true;
                boolean captureNext = getIntent().getBooleanExtra("er_capture118",false);
                Os.setenv("BB_ELDEN_BATCH117","0",true);
                Os.setenv("BB_ER_DIRECT118",directCopy?"1":"0",true);
                boolean tail124 = false; // Superseded experimental policy, not part of this APK.
                Os.setenv("BB_ER_TAIL124",tail124?"1":"0",true);
                boolean open124 = false; // Superseded experimental policy, not part of this APK.
                Os.setenv("BB_ER_OPEN124",open124?"1":"0",true);
                boolean prefix129 = false; // Superseded experimental policy, not part of this APK.
                Os.setenv("BB_ER_PREFIX129",prefix129?"1":"0",true);
                boolean dual130 = false; // Superseded experimental policy, not part of this APK.
                Os.setenv("BB_ER_DUAL130",dual130?"1":"0",true);
                boolean paced134 = true;
                boolean overlap157 = baseGame && directCopy && paced134;
                Os.setenv("BB_ER_OVERLAP157",overlap157?"1":"0",true);
                boolean sync171 = baseGame && getIntent().getBooleanExtra("er_sync171", true);
                Os.setenv("BB_ER_SYNC171",sync171?"1":"0",true);
                Os.setenv("BB_ER_SYNC_STATS171",baseGame && diagnostics?"1":"0",true);
                LogExport.note(this,"ER172 sync="+sync171+"\n");
                boolean feed169 = overlap157 && getIntent().getBooleanExtra("er_feed169", false);
                Os.setenv("BB_ER_FEED169",feed169?"1":"0",true);
                LogExport.note(this,"ER169 adaptive="+feed169+"\n");
                boolean feed168 = feed169 || (overlap157 && getIntent().getBooleanExtra("er_feed168", false));
                Os.setenv("BB_ER_FEED168",feed168?"1":"0",true);
                LogExport.note(this,"ER168 adaptive="+feed168+"\n");
                boolean feed167 = feed168 || (overlap157 && getIntent().getBooleanExtra("er_feed167", false));
                Os.setenv("BB_ER_FEED167",feed167?"1":"0",true);
                LogExport.note(this,"ER167 feed="+feed167+"\n");
                boolean lead166 = feed167 || (overlap157 && getIntent().getBooleanExtra("er_lead166", false));
                Os.setenv("BB_ER_LEAD166",lead166?"1":"0",true);
                LogExport.note(this,"ER166 lead="+lead166+"\n");
                LogExport.note(this,"ER159 drain overlap="+overlap157+"\n");
                boolean split134 = false; // Superseded experimental policy, not part of this APK.
                boolean scoped134 = false; // Superseded experimental policy, not part of this APK.
                Os.setenv("BB_DIRECT_MEMORY_ACCESS","0",true);
                boolean memo135 = true;
                boolean rescue140 = paced134;
                Os.setenv("BB_ER_RESCUE140",rescue140?"1":"0",true);
                LogExport.note(this,"ER143 rescue=" + rescue140 + "\n");
                Os.setenv("BB_ER_MEMO135",memo135?"1":"0",true);
                LogExport.note(this,"ER135 compactMemo=" + memo135 + "\n");
                Os.setenv("BB_ER_PACED134",paced134?"1":"0",true);
                Os.setenv("BB_ER_SPLIT134",split134?"1":"0",true);
                Os.setenv("BB_ELDEN_SCOPED_SUBMIT_COPY",paced134 && scoped134?"1":"0",true);
                LogExport.note(this,"ER134 paced=" + paced134 + " split=" + split134 + " scoped=" + scoped134 + "\n");
                LogExport.note(this,"ER130 dualFeed=" + dual130 + "\n");
                LogExport.note(this,"ER129 prefixFeed=" + prefix129 + "\n");
                LogExport.note(this,"ER124 closedFeed=" + tail124 + " openFeed=" + open124 + "\n");
                Os.setenv("BB_ER_CAPTURE118",captureNext?"1":"0",true);
                LogExport.note(this,"ER118 directCopy=" + (directCopy?"ON":"OFF")
                        + " instanceBatch=OFF captureNext=" + captureNext + "\n");
                // Ignore retired preferences and any stale per-game environment.
                Os.setenv("BB_ELDEN_PROFILE221","0",true);
                Os.setenv("BB_ELDEN_NATIVE_READ223","0",true);
                boolean pages173 = baseGame && getIntent().getBooleanExtra("er_pages173", true);
                if (baseGame) Os.setenv("BB_ER_PAGE173",pages173?"1":"0",true);
                else Os.unsetenv("BB_ER_PAGE173");
                LogExport.note(this,"ER173 demandPages="+pages173+"\n");
                Os.setenv("BB_ELDEN_INLINE_SIGNALS","0",true);
                Os.setenv("BB_ELDEN_PENDING223","0",true);
                Os.setenv("BB_ELDEN_GEOMETRY211","0",true);
                LogExport.note(this, "ER241 empty239=" + !baseGame + " FEX cpuBase=0.2.33 nativeReads=false pending=false inlineSignals=false pipePark=false\n");
                boolean vrs = true;
                Os.setenv("BB_ELDEN_VRS",vrs?"1":"0",true);
                LogExport.note(this,"ER119 selective VRS 2x1 requested=" + vrs + "\n");
                Os.setenv("BB_ELDEN_VRS_CUTOUT","0",true);
                Os.setenv("BB_FRAME_GEN", "off", true);
                Os.setenv("BB_UPSCALER", "off", true);
                Os.setenv("BB_OBJECT_MOTION", "0", true);
                for (String key : new String[]{"BB_LSFG_DLL", "BB_SKIN_BATCH", "BB_SKIN_BATCH_MV",
                                               "BB_CS_SPLIT", "BB_VELOCITY_PS",
                                               "BB_UPSCALE_BEFORE_CS", "BB_HUDLESS_PS"}) Os.unsetenv(key);
                Os.unsetenv("BB_AOT");
                Os.unsetenv("BB_AOT_MISS_LOG");
                int p = bootArgs.indexOf("--patches"), label = bootArgs.indexOf("--patch-labels");
                LogExport.note(this, "ER224 profile=0.2.16 entry=libmain.so renderer=libbbgpu.so experimental=" + (directCopy?"1":"0") + " mode=0 instances239=false\n");
                LogExport.note(this, EldenCpuMonitor.launcherSummary());
                LogExport.note(this, "Launcher patch arguments: " +
                    (p >= 0 && p+1 < bootArgs.size()
                        ? new File(bootArgs.get(p+1)).getName() + " (" + new File(bootArgs.get(p+1)).length() + " bytes)"
                        : "none") + "; labels: " +
                    (label >= 0 && label+1 < bootArgs.size() ? bootArgs.get(label+1) : "none") + "\n");
                File captures = new File(d, "captures");
                captures.mkdirs();
                Os.setenv("BB_CAPTURE_DIR", captures.getAbsolutePath(), true);
                Os.setenv("BB_CAPTURE_BY_FLIP", "1", true);
            }
        } catch (Exception e) {
            throw new RuntimeException(e);
        }
        super.onCreate(savedInstanceState);
    }

    @Override
    protected String[] getLibraries() {
        // libbbgpu.so is not loaded on its own: its runtime_* imports live in libmain.so, which
        // loads it as a dependency (the bionic linker looks them up in that load group's root).
        return new String[] {"c++_shared", "SDL3", "avutil", "swresample", "swscale", "avcodec", "avformat",
                             "main"};
    }

    @Override
    public void loadLibraries() {
        try {
            super.loadLibraries();
            nativeLibrariesLoaded = true;
        } catch (UnsatisfiedLinkError | RuntimeException failure) {
            LogExport.startupFailure(this, "Loading SDL native libraries", failure);
            throw failure;
        }
    }

    @Override
    protected String[] getArguments() {
        return bootArgs.toArray(new String[0]);
    }

    /** Called by the port (runtime_restart, through JNI on one of its threads) just before it ends
     *  this process: the game starts again in a new one (Restart). */
    public void restartApp() {
        Intent i = new Intent(this, Restart.class);
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        i.putExtra("pid", Process.myPid());
        startActivity(i);
    }

    /** Starts GameActivity again once the old game process has ended (its GPU device and memory
     *  released); runs in a process of its own (android:process=":restart"). */
    public static class Restart extends Activity {
        @Override
        protected void onCreate(Bundle savedInstanceState) {
            super.onCreate(savedInstanceState);
            int pid = getIntent().getIntExtra("pid", 0);
            if (pid > 0) {
                Process.killProcess(pid);
                for (int i = 0; i < 200 && new File("/proc/" + pid).exists(); i++) {
                    try {
                        Thread.sleep(25);
                    } catch (InterruptedException e) {
                        break;
                    }
                }
            }
            Intent i = new Intent(this, getIntent().getBooleanExtra("return_launcher",false)
                ? Launcher.class : GameActivity.class);
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
            startActivity(i);
            finish();
            Runtime.getRuntime().exit(0);
        }
    }
}
