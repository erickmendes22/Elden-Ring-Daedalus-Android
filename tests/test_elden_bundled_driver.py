"""Exercise Launcher's actual ZIP install method on the bundled APK driver.

Only the Android API level and JSONObject accessors are substituted on the host.
Python's JSON parser supplies the metadata from the actual archives, rather than
implementing a second metadata parser. No game files or device logs are needed.
"""
from pathlib import Path
import hashlib
import io
import json
import subprocess
import shutil
import sys
import tempfile
import zipfile

root = Path(__file__).resolve().parents[1]
app = root / "android/scripts/g2/game_app"
launcher = (app / "Launcher.java").read_text()

def method(signature):
    start = launcher.index(signature)
    end = launcher.index("\n    }\n", start) + len("\n    }")
    return launcher[start:end]

def jq(value):
    return json.dumps(value, ensure_ascii=True)

def rewrite(archive, metadata):
    out = io.BytesIO()
    with zipfile.ZipFile(io.BytesIO(archive)) as src, zipfile.ZipFile(out, "w") as dst:
        for entry in src.infolist():
            data = src.read(entry.filename)
            if entry.filename == "meta.json":
                data = (json.dumps(metadata, indent=2) + "\n").encode()
            dst.writestr(entry, data)
    return out.getvalue()

with zipfile.ZipFile(sys.argv[1]) as apk:
    archive = apk.read("assets/drivers/Turnip_V41_Elden_Ring_ER23.zip")
with zipfile.ZipFile(io.BytesIO(archive)) as z:
    raw = z.read("meta.json").decode()
    meta = json.loads(raw)
    digest = hashlib.sha256(z.read(meta["libraryName"])).hexdigest()
assert meta["name"] == "TURNIP ELDEN RING"
assert meta["packageVersion"] == "ER23"
assert meta["libraryName"] == "libvulkan_freedreno.so"
legacy = dict(meta, name="Turnip V41 Elden Ring ER23")
invalid = dict(meta, packageVersion="ER22")
other = dict(meta, libraryName="../libvulkan_freedreno.so")
fixtures = [archive, rewrite(archive, legacy), rewrite(archive, invalid), rewrite(archive, other)]
cases = []
for data in fixtures:
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        raw_metadata = z.read("meta.json").decode()
        parsed = json.loads(raw_metadata)
    cases.append("if (raw.equals(" + jq(raw_metadata) + ")) {"
                 + "".join("values.put(" + jq(key) + "," + jq(str(parsed[key])) + ");"
                           for key in ("name", "packageVersion", "libraryName", "minApi"))
                 + "return;}")

harness = '''package com.daedalus.eldenring;
import java.io.*;
import java.nio.file.*;
import java.security.*;
import java.util.*;
import java.util.zip.*;
public class DriverInstallHarness {
  static class android { static class os { static class Build {
    static class VERSION { static final int SDK_INT=35; }
  }}}
  static class JSONObject {
    Map<String,String> values=new HashMap<>();
    JSONObject(String raw) { CASES throw new IllegalArgumentException("Unknown test fixture"); }
    String optString(String k) {return optString(k,"");}
    String optString(String k,String d) {return values.getOrDefault(k,d);}
    int optInt(String k,int d) {try{return Integer.parseInt(optString(k));}catch(Exception e){return d;}}
  }
  final File storage;
  DriverInstallHarness(File storage){this.storage=storage;}
  File driversDir(){return storage;}
  METHODS
  static void check(boolean b,String message){if(!b)throw new AssertionError(message);}
  static byte[] bytes(File f)throws IOException{return Files.readAllBytes(f.toPath());}
  static String sha(File f)throws Exception{return java.util.HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256").digest(bytes(f)));}
  public static void main(String[] args)throws Exception{
    File storage=new File(args[0]);check(storage.mkdirs(),"storage");
    DriverInstallHarness h=new DriverInstallHarness(storage);
    String stable="Turnip_V41_Elden_Ring_ER23";
    File dir=new File(storage,stable);
    File lib=new File(dir,"libvulkan_freedreno.so");
    // Clean install using the exact APK asset.
    String name=h.unpackDriver(new FileInputStream(args[1]),stable,true);
    check(stable.equals(name),"fresh install directory");
    check("TURNIP ELDEN RING".equals(packageMeta(dir).optString("name")),"public label");
    check(sha(lib).equals(args[5]),"binary content");
    check("libvulkan_freedreno.so".equals(checkedTurnip(dir)),"load validation");
    // Upgrade with the previous ER23 directory already present.
    Files.copy(Path.of(args[6]),new File(dir,"meta.json").toPath(),StandardCopyOption.REPLACE_EXISTING);
    check(!"TURNIP ELDEN RING".equals(packageMeta(dir).optString("name")),"legacy fixture");
    name=h.unpackDriver(new FileInputStream(args[1]),stable,true);
    check(stable.equals(name),"upgrade install directory");
    check("TURNIP ELDEN RING".equals(packageMeta(dir).optString("name")),"upgrade label");
    check(sha(lib).equals(args[5]),"upgrade binary");
    // Wrong bundle version/library must not replace the installed driver.
    for(int i=3;i<=4;i++){
      byte[] before=bytes(new File(dir,"meta.json"));
      try{h.unpackDriver(new FileInputStream(args[i]),stable,true);throw new AssertionError("invalid package accepted");}
      catch(IOException expected){}
      check(Arrays.equals(before,bytes(new File(dir,"meta.json"))),"valid metadata preserved");
      check(sha(lib).equals(args[5]),"valid driver preserved");
    }
    // Imported custom ZIP still uses a separate directory.
    String custom=h.unpackDriver(new FileInputStream(args[2]),"driver",false);
    check(custom.startsWith("custom_") && !stable.equals(custom),"custom directory");
    check(sha(new File(new File(storage,custom),"libvulkan_freedreno.so")).equals(args[5]),"custom binary");
    check(Arrays.stream(Objects.requireNonNull(storage.list())).noneMatch(n->n.startsWith(".new-")),"temporary cleanup");
    System.out.println("PASS actual APK driver: clean install, migration, custom import, invalid-package rejection, unchanged library");
  }
}
'''
harness = harness.replace("CASES", "\n".join(cases)).replace("METHODS", "\n".join(
    method(sig) for sig in (
        "private static JSONObject packageMeta(",
        "private static String packageLibrary(",
        "private static String checkedTurnip(",
        "private synchronized String unpackDriver(",
        "private static void deleteTree(",
        "private static String readText(",
    )
))
with tempfile.TemporaryDirectory() as tmp:
    t = Path(tmp)
    paths = [t / f"fixture{i}.zip" for i in range(len(fixtures))]
    for path, data in zip(paths, fixtures):
        path.write_bytes(data)
    with zipfile.ZipFile(paths[1]) as legacy_zip:
        (t / "legacy.json").write_bytes(legacy_zip.read("meta.json"))
    (t / "DriverInstallHarness.java").write_text(harness)
    javac = ["javac"] if shutil.which("javac") else ["java", "--module", "jdk.compiler/com.sun.tools.javac.Main"]
    subprocess.run([*javac, "-d", tmp, str(app / "EldenDriver.java"), str(t / "DriverInstallHarness.java")], check=True)
    subprocess.run(["java", "-cp", tmp, "com.daedalus.eldenring.DriverInstallHarness",
                    str(t / "drivers"), *map(str, paths), digest, str(t / "legacy.json")], check=True)
