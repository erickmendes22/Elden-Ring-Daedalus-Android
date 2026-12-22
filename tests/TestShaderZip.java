package com.daedalus.eldenring;
import java.io.*;
import java.nio.file.*;
import java.util.zip.*;
public class TestShaderZip {
 public static void main(String[] args) throws Exception {
  File input = new File(args[0]);
  if(args.length==1){
   String line="SPV1 000000001234abcd 0000000000000123 5\n0723020300010600000000000000000100000000\n";
   Files.writeString(input.toPath(),line);
   assert ShaderZip.count(input)==0;
   Files.writeString(input.toPath(),line+"SPV1 000000001234abce 0000000000000124 0\nEND1 2 1\n");
   assert ShaderZip.count(input)==1;
   ByteArrayOutputStream out=new ByteArrayOutputStream();
   int n=ShaderZip.write(input,out);
   assert n==1;
   try(ZipInputStream zip=new ZipInputStream(new ByteArrayInputStream(out.toByteArray()))){
    assert zip.getNextEntry().getName().equals(input.getName());
    assert zip.getNextEntry().getName().equals("shaders/000000001234abcd-0000000000000123.spv");
    byte[] data=zip.readAllBytes();
    assert data.length==20 && data[0]==3 && data[1]==2 && data[2]==35 && data[3]==7;
   }
   Files.writeString(input.toPath(),line.replace("07230203","07230000")+"END1 1 0\n");
   try{ShaderZip.write(input,new ByteArrayOutputStream());throw new AssertionError();}
   catch(IOException expected){}
  }else try(FileOutputStream out=new FileOutputStream(args[1])){System.out.println(ShaderZip.write(input,out));}
 }
}
