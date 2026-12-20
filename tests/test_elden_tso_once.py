"""Elden Ring always launches with scalar TSO off."""
from pathlib import Path


def test_tso_policy():
    root = Path(__file__).resolve().parents[1]
    app = root / "android/scripts/g2/game_app"
    launcher = (app / "Launcher.java").read_text()
    activity = (app / "GameActivity.java").read_text()
    native = (root / "src/guest_cpu_fex.cpp").read_text()
    for token in ("disableTsoOnce", "DISABLE_TSO_ONCE", "elden.disable_tso_once", "FEX TSO for"):
        assert token not in launcher + activity
    assert activity.count("FEX_TSOENABLED") == 1
    assert activity.index('Os.setenv("BB_ELDEN_SAVE_100"') < activity.index(
        'Os.setenv("FEX_TSOENABLED", "0", true)')
    assert native.index("FEXCore::Config::Load();") < native.index(
        'Config::Set(FEXCore::Config::CONFIG_TSOENABLED, "0")') < native.index(
        "Get_TSOENABLED()()")


def test_lifecycle():
    from subprocess import run
    from tempfile import TemporaryDirectory
    app = Path(__file__).resolve().parents[1] / "android/scripts/g2/game_app"
    game, launcher = app / "GameActivity.java", app / "Launcher.java"
    g = game.read_text()
    start = g.index('Os.setenv("FEX_TSOENABLED"')
    assert g.index('new String[] {"env.txt"') < start < g.rindex('super.onCreate(savedInstanceState)')
    source = """
import com.sun.source.util.JavacTask;
import javax.tools.*;
import java.util.*;
class GameActivity {
 static class Os {
  static String value;
  static void setenv(String k,String v,boolean overwrite){
   if(!k.equals("FEX_TSOENABLED") || !overwrite)throw new Error();
   value=v;
  }
 }
 void boot(Object savedInstanceState, String expect){
  Os.value=expect.equals("0")?"1":"0";
  RECEIVE
  if(!Os.value.equals(expect))throw new Error();
 }
 public static void main(String[] args)throws Exception{
  var compiler=ToolProvider.getSystemJavaCompiler();
  var errors=new DiagnosticCollector<JavaFileObject>();
  try(var files=compiler.getStandardFileManager(errors,null,null)){
   ((JavacTask)compiler.getTask(null,files,errors,null,null,files.getJavaFileObjects(args))).parse();
   for(var e:errors.getDiagnostics())if(e.getKind()==Diagnostic.Kind.ERROR)throw new Error(e.toString());
  }
  var a=new GameActivity();
  for(int j=0;j<1000;j++){
    a.boot(null,"0");
    a.boot(new Object(),"0");
  }
 }
}
""".replace(' RECEIVE', g[start:g.index(';', start)+1])
    with TemporaryDirectory() as tmp:
        test = Path(tmp) / 'GameActivity.java'
        test.write_text(source)
        run(['java', str(test), str(launcher), str(game)], check=True)


if __name__ == "__main__":
    test_tso_policy()
    test_lifecycle()
