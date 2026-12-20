package com.daedalus.eldenring;

import android.app.*;
import android.content.*;
import android.net.Uri;
import android.os.Environment;
import android.provider.DocumentsContract;
import java.io.*;
import java.util.regex.*;

/** Adapted from iss_android experimental-bionic BionicPkgInstaller.
 * orbis-pkg-util, installed directly into the selected local directory. */
final class PkgInstaller {
 static final int BASE=20, UPDATE=21, DESTINATION=22, DLC=23;
 interface State {void set(boolean busy,String message);}
 private final Activity activity;private final State state;
 private Uri selected;private boolean update,dlc;private volatile boolean running;
 PkgInstaller(Activity a,State s){activity=a;state=s;}
 boolean busy(){return running||selected!=null;}
 void pick(boolean replacing){pick(replacing?1:0);}
 void pick(int mode){
  boolean replacing=mode!=0;
  if(busy())return;
  dlc=mode==2;
  if(replacing&&!new File(game(),"eboot.bin").isFile()&&!(!dlc&&new File(game(),".er-incomplete").isFile())){state.set(false,text("Select the base game before installing an update.", "Selecione o jogo base antes da atualização."));return;}
  update=replacing;
  activity.startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION),dlc?DLC:replacing?UPDATE:BASE);
 }
 private static String text(String en,String pt){return "pt".equals(AppLanguage.code())?pt:AppLanguage.text(en);}
 private File game(){return new File(activity.getSharedPreferences("launcher",0).getString("game_dir",""));}
 boolean result(int request,int result,Intent data){
  if(request!=DLC&&request!=BASE&&request!=UPDATE&&request!=DESTINATION)return false;
  if(result!=Activity.RESULT_OK||data==null||data.getData()==null){selected=null;state.set(false,text("Installation canceled.", "Instalação cancelada."));return true;}
  try{
   if(request==DLC||request==BASE||request==UPDATE){selected=data.getData();dlc=request==DLC;update=dlc||request==UPDATE;
    if(dlc){install(Uri.fromFile(game()));}
    else if(update){new AlertDialog.Builder(activity).setTitle(text("Install update?", "Instalar atualização?")).setMessage(text("Matching files will be replaced directly in the game folder. TITLE_ID will be validated before extraction.", "Os arquivos correspondentes serão substituídos diretamente na pasta do jogo. TITLE_ID será validado antes da extração.")).setNegativeButton(text("Cancel", "Cancelar"),(d,w)->{selected=null;state.set(false,text("Installation canceled.", "Instalação cancelada."));}).setPositiveButton(text("Install", "Instalar"),(d,w)->install(Uri.fromFile(game()))).setOnCancelListener(d->{selected=null;state.set(false,text("Installation canceled.", "Instalação cancelada."));}).show();}
    else {
     Intent choose=new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
       .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION|Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
     activity.startActivityForResult(choose,DESTINATION);
     state.set(false,text("Choose the parent folder for Elden Ring.","Escolha a pasta onde instalar Elden Ring."));
    }
   }else{
    Uri dest=data.getData();try{activity.getContentResolver().takePersistableUriPermission(dest,data.getFlags()&(Intent.FLAG_GRANT_READ_URI_PERMISSION|Intent.FLAG_GRANT_WRITE_URI_PERMISSION));}catch(SecurityException ignored){}
    // The selected tree is a parent; never install directly into it.
    install(dest);
   }
  }catch(Exception e){selected=null;state.set(false,e.getMessage());}return true;
 }
 private void install(Uri destination){
  if(running||selected==null)return;final Uri source=selected;selected=null;running=true;state.set(true,text("Preparing PKG installation…", "Preparando instalação PKG…"));
  new Thread(()->{String message;
   try{

    File pkg=local(source,false),dest=local(destination,true);
    message=installRing(pkg,dest);
   }catch(Exception e){message=text("Installation failed: ", "Falha na instalação: ")+e.getMessage();}
   running=false;stateOnUi(false,message);
  },"elden-ring-pkg-install").start();
 }
 private String installRing(File pkg,File dest)throws Exception{
  if(!pkg.isFile()||!pkg.canRead()||!dest.isDirectory()||!dest.canWrite())throw new IOException("PKG / "+dest);
  File helper=new File(activity.getApplicationInfo().nativeLibraryDir,"liborbis_pkg.so");
  EldenPackage meta=new EldenPackage(pkg,update,dlc);
  String id=meta.id;
  if(update)EldenFiles.check(dest.equals(game().getCanonicalFile())&&meta.matchesInstalled(dest,Launcher.sfoValue(dest.getPath(),"TITLE_ID"))
     && !pkg.toPath().startsWith(dest.toPath()),text("Check title and keep the PKG outside the game folder","Confira o título e deixe o PKG fora da pasta do jogo"));
  EldenFiles.check(helper.isFile(),"liborbis_pkg.so");
  File target=meta.install(dest,(folder,force)->{
   stateOnUi(true,text("Extracting directly to ","Extraindo diretamente em ")+folder);
   if(force)execute(helper,folder,"extract",pkg.getPath(),"--output",folder.getPath(),"--force");
   else execute(helper,folder,"extract",pkg.getPath(),"--output",folder.getPath());
   if(!dlc)EldenFiles.check(id.equals(Launcher.sfoValue(folder.getPath(),"TITLE_ID")),"TITLE_ID");
  });
  if(!dlc){
   EldenFiles.check(activity.getSharedPreferences("launcher",0).edit().putString("game_dir",target.getPath()).commit(),target.getPath());
  }
  return text("Installed in ","Instalado em ")+target;
 }
 private void stateOnUi(boolean busy,String message){activity.runOnUiThread(()->{if(!activity.isFinishing()&&!activity.isDestroyed())state.set(busy,message);});}
 private String execute(File helper,File dest,String... args)throws Exception{
  java.util.ArrayList<String> command=new java.util.ArrayList<>();command.add("/system/bin/linker64");command.add(helper.getPath());java.util.Collections.addAll(command,args);
  ProcessBuilder builder=new ProcessBuilder(command).directory(dest).redirectErrorStream(true);
  builder.environment().put("LD_LIBRARY_PATH",activity.getApplicationInfo().nativeLibraryDir);
  Process process=builder.start();
  final StringBuilder log=new StringBuilder();
  final java.util.concurrent.atomic.AtomicReference<String> progress=new java.util.concurrent.atomic.AtomicReference<>("");
  final java.util.concurrent.atomic.AtomicReference<IOException> readFailure=new java.util.concurrent.atomic.AtomicReference<>();
  Thread drain=new Thread(()->{
   try(Reader reader=new InputStreamReader(process.getInputStream())){
    char[] buffer=new char[4096];StringBuilder line=new StringBuilder();int n;
    while((n=reader.read(buffer))!=-1){
     for(int i=0;i<n;i++){
      char c=buffer[i];
      if(c=='\r'||c=='\n'){
       if(line.length()>0){
        String value=line.toString();progress.set(value);
        synchronized(log){if(log.length()>32000)log.delete(0,log.length()-16000);log.append(value).append('\n');}
        line.setLength(0);
       }
      }else if(line.length()<4096)line.append(c);
     }
    }
    if(line.length()>0){String value=line.toString();progress.set(value);synchronized(log){log.append(value).append('\n');}}
   }catch(IOException e){readFailure.set(e);}
  },"elden-ring-pkg-output");
  drain.setDaemon(true);drain.start();
  long start=android.os.SystemClock.elapsedRealtime();
  boolean extracting=args.length>0&&"extract".equals(args[0]);
  try{
   while(!process.waitFor(3,java.util.concurrent.TimeUnit.SECONDS)){
    if(extracting){
     long elapsed=(android.os.SystemClock.elapsedRealtime()-start)/1000;
     String line=progress.get();if(line.length()>140)line=line.substring(line.length()-140);
     String msg=text("Extracting PKG", "Extraindo PKG")+" ("+(elapsed/60)+"m "+(elapsed%60)+"s)";
     if(!line.isEmpty())msg+="\n"+line;
     stateOnUi(true,msg);
    }
   }
   drain.join(5000);
   int exit=process.exitValue();
   String output; synchronized(log){output=log.toString();}
   if(exit!=0)throw new IOException(text("PKG extractor (","Extrator PKG (")+exit+"): "+output.substring(Math.max(0,output.length()-1800)));
   if(readFailure.get()!=null)throw readFailure.get();
   return output;
  }catch(InterruptedException e){process.destroyForcibly();Thread.currentThread().interrupt();throw new IOException("PKG extraction interrupted",e);}
 }
 private File local(Uri uri,boolean directory)throws Exception{
  if(directory&&"file".equals(uri.getScheme())){File file=new File(uri.getPath()).getCanonicalFile();if(file.equals(game().getCanonicalFile()))return file;throw new IOException(text("Invalid destination.", "Destino inválido."));}
  String path=null;
  if("com.android.externalstorage.documents".equals(uri.getAuthority())){
   String id=directory?DocumentsContract.getTreeDocumentId(uri):DocumentsContract.getDocumentId(uri);int at=id.indexOf(':');if(at<1)throw new IOException(text("Select local storage.", "Selecione armazenamento local."));
   String volume=id.substring(0,at);if(!volume.matches("[A-Za-z0-9_-]+"))throw new IOException(text("Invalid volume.", "Volume inválido."));
   File root="primary".equalsIgnoreCase(volume)?Environment.getExternalStorageDirectory():new File("/storage",volume);
   File file=new File(root,id.substring(at+1)).getCanonicalFile();if(!file.toPath().startsWith(root.getCanonicalFile().toPath()))throw new IOException(text("Invalid path.", "Caminho inválido."));return file;
  }
  if(!directory){try(android.database.Cursor c=activity.getContentResolver().query(uri,new String[]{"_data"},null,null,null)){if(c!=null&&c.moveToFirst())path=c.getString(0);}catch(Exception ignored){}
   if(path==null)try{String id=DocumentsContract.getDocumentId(uri);if(id.startsWith("raw:"))path=id.substring(4);}catch(Exception ignored){}
  }
  // Android Downloads/media providers may omit _data even for a local file.
  // Resolve the user's opened descriptor without copying a multi-GB PKG into app storage.
  if(path==null&&!directory){
   try(android.os.ParcelFileDescriptor fd=activity.getContentResolver().openFileDescriptor(uri,"r")){
    if(fd!=null){String resolved=android.system.Os.readlink("/proc/self/fd/"+fd.getFd());
     File local=new File(resolved);if(local.isFile()&&local.canRead())return local.getCanonicalFile();}
   }catch(Exception ignored){}
  }
  if(path!=null){File file=new File(path).getCanonicalFile();if(file.toPath().startsWith(new File("/storage").getCanonicalFile().toPath()))return file;}
  throw new IOException(text("Select a local folder or PKG. Cloud files do not support direct installation.", "Selecione uma pasta ou PKG local. Arquivos em nuvem não permitem instalação direta."));
 }
}
