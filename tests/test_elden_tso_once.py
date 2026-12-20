"""Run with Python 3 and JDK 17+. Exercise the launch snippets without an APK."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[1]
app = root / 'android/scripts/g2/game_app'
launcher, game = [app / name for name in ('Launcher.java', 'GameActivity.java')]
l, g = launcher.read_text(), game.read_text()
native = (root / 'src/guest_cpu_fex.cpp').read_text()
assert l.index('check(options,"60 FPS"') < l.index('disableTsoOnce = new CheckBox') < l.index('LinearLayout effects=card(patches')
assert 'disableTsoOnce.setSaveEnabled(false)' in l
assert g.index('new String[] {"env.txt"') < g.index('Os.setenv("FEX_TSOENABLED"') < g.rindex('super.onCreate(savedInstanceState)')
assert native.index('CreateEnvironmentLayer(environ)') < native.index('Config::Load();') < native.index('Get_TSOENABLED()') < native.index('::CreateNewContext(')

send = l[l.index('if (eldenRingApp() && disableTsoOnce'):l.index('if (!eldenRingApp()) i.addFlags')]
key = next(line for line in g.splitlines() if 'String DISABLE_TSO_ONCE =' in line)
receive = g[g.index('Intent launch = getIntent();'):g.index('LogExport.note(this, "Elden FEX TSO')]
source = """
import com.sun.source.util.JavacTask;
import javax.tools.*;
import java.util.*;
class GameActivity {
 KEY
 boolean ring;
 static class Box {
  boolean checked;
  boolean isChecked(){return checked;}
  void setChecked(boolean v){checked=v;}
 }
 static class Intent extends HashMap<String,Boolean> {
  void putExtra(String k,boolean v){put(k,v);}
  boolean getBooleanExtra(String k,boolean d){return getOrDefault(k,d);}
  void removeExtra(String k){remove(k);}
 }
 Box disableTsoOnce;
 Intent intent;
 Intent getIntent(){return intent;}
 boolean eldenRingApp(){return ring;}
 void send(){
  Intent i = intent = new Intent();
  SEND
 }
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
  a.ring=true;
  a.boot(null,"1");
  a.send();a.boot(null,"1");
  a.disableTsoOnce=new Box();
  for(int j=0;j<1000;j++){
   a.disableTsoOnce.setChecked(true);
   a.send();a.boot(null,"0");a.boot(null,"1");
   a.send();a.boot(null,"1");
   a.disableTsoOnce.setChecked(true);
   a.send();a.boot(new Object(),"1");a.boot(null,"1");
  }
  a.ring=false;a.disableTsoOnce.setChecked(true);a.send();
  if(!a.intent.isEmpty())throw new Error();
  System.out.println("PASS Java syntax and one-shot intent lifecycle");
 }
}
""".replace(' KEY', key).replace(' SEND', send).replace(' RECEIVE', receive)
with TemporaryDirectory() as tmp:
    test = Path(tmp) / 'GameActivity.java'
    test.write_text(source)
    run(['java', str(test), str(launcher), str(game)], check=True)
