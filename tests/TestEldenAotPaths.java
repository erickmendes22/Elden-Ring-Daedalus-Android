// SPDX-License-Identifier: GPL-2.0-or-later
package dev.unchartedg2.game;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.regex.*;

public class TestEldenAotPaths {
    static void words(DataOutputStream out,long... values)throws IOException {
        for(long v:values)out.writeLong(Long.reverseBytes(v));
    }
    public static void main(String[] args)throws Exception {
        Path dir=Files.createTempDirectory("elden-aot-paths");
        try {
            Path prx=Files.createDirectories(dir.resolve("CUSA18723/sce_module"));
            List<String> expected=List.of("libc.prx","libSceFios2.prx","libSceNpCppWebApi.prx");
            Files.writeString(prx.getParent().resolve("eboot.bin"),"test");
            for(String name:expected) Files.writeString(prx.resolve(name),"test");
            AotBootImage.checkGameFiles(prx.getParent());
            Path boot=dir.resolve("source.bin"),manifest=dir.resolve("link.json");
            try(DataOutputStream out=new DataOutputStream(Files.newOutputStream(boot))){
                out.writeBytes("BBPROBE5");
                words(out,16384,16,4,0,0,0,0,0,0,0,0,3);
                for(int i=1;i<=3;i++)words(out,4096*i,4096,4096*i,0,0,0,0);
                words(out,0);
                for(int i=0;i<4;i++)words(out,4096*i,4096,5);
                out.write(new byte[16384]);
            }
            Files.writeString(manifest,"stale sce_module/libc.prx");
            AotBootImage.write(boot,null,dir.resolve("boot-linked.bin"),manifest);
            Matcher m=Pattern.compile("\"file\"\\s*:\\s*\"([^\"]+)\"").matcher(Files.readString(manifest));
            List<String> files=new ArrayList<>();
            while(m.find()){
                String name=m.group(1);
                // bb-recomp with --game-dir uses sce_module as the PRX root.
                Path file=prx.resolve(name);
                if(!Files.isRegularFile(file))throw new IOException("cannot read "+file);
                files.add(name);
            }
            if(!files.equals(expected))throw new AssertionError(files);
            System.out.println("PASS all three PRX paths relative to sce_module");
        } finally {
            try(var paths=Files.walk(dir)){
                for(Path path:paths.sorted(Comparator.reverseOrder()).toArray(Path[]::new))
                    Files.deleteIfExists(path);
            }
        }
    }
}
