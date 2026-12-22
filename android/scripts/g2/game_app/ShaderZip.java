package com.daedalus.eldenring;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/** Convert the manual frame export to little-endian SPIR-V without loading the whole dump. */
final class ShaderZip {
    static int count(File file) {
        if (file == null) return 0;
        try (RandomAccessFile f = new RandomAccessFile(file, "r")) {
            f.seek(Math.max(0,f.length()-96));
            for (String row; (row=f.readLine())!=null;) {
                if (row.matches("END1 [0-9]+ [0-9]+") && f.getFilePointer()==f.length()) {
                    String[] x=row.split(" ");
                    return Integer.parseInt(x[1])-Integer.parseInt(x[2]);
                }
            }
        } catch (IOException | NumberFormatException ignored) {}
        return 0;
    }
    static int write(File file, OutputStream destination) throws IOException {
        int expected=count(file), written=0, absent=0;
        if (expected<=0) throw new IOException("No complete SPIR-V capture");
        try (ZipOutputStream zip=new ZipOutputStream(new BufferedOutputStream(destination,65536));
             BufferedReader reader=new BufferedReader(new InputStreamReader(
                 new FileInputStream(file), StandardCharsets.UTF_8),65536)) {
            zip.putNextEntry(new ZipEntry(file.getName()));
            try (InputStream in=new FileInputStream(file)) {
                byte[] buf=new byte[65536];
                for (int n;(n=in.read(buf))!=-1;) zip.write(buf,0,n);
            }
            zip.closeEntry();
            byte[] line=new byte[256];
            for (String row;(row=reader.readLine())!=null;) {
                if (row.startsWith("END1 ")) {
                    if (written!=expected || !row.equals("END1 "+(written+absent)+" "+absent))
                        throw new IOException("Incomplete SPIR-V collection");
                    return written;
                }
                if (!row.startsWith("SPV1 ")) continue;
                if (!row.matches("SPV1 [a-f0-9]{16} [a-f0-9]{16} [0-9]+"))
                    throw new IOException("Invalid SPIR-V header");
                String[] h=row.split(" ");
                int left=Integer.parseInt(h[3]);
                if (left==0) {absent++;continue;}
                if (left<5 || left>24*1024*1024) throw new IOException("Invalid word count");
                zip.putNextEntry(new ZipEntry("shaders/"+h[1]+"-"+h[2]+".spv"));
                boolean first=true;
                while(left>0){
                    String data=reader.readLine();
                    int n=Math.min(left,64);
                    if(data==null || data.length()!=8*n || (first&&!data.startsWith("07230203")))
                        throw new IOException("Invalid shader data");
                    for(int i=0;i<n;i++){
                        int word=0;
                        for(int j=0;j<8;j++){
                            int v=Character.digit(data.charAt(i*8+j),16);
                            if(v<0)throw new IOException("Invalid hex");
                            word=(word<<4)|v;
                        }
                        for(int j=0;j<4;j++)line[i*4+j]=(byte)(word>>>(8*j));
                    }
                    zip.write(line,0,n*4);
                    first=false;
                    left-=n;
                }
                zip.closeEntry();
                written++;
            }
            throw new IOException("Missing END1");
        }
    }
}
