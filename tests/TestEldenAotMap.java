// SPDX-License-Identifier: GPL-2.0-or-later
package dev.unchartedg2.game;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

public class TestEldenAotMap {
    public static void main(String[] args) throws IOException {
        Path dir=Files.createTempDirectory("elden-map");
        Path entries=dir.resolve("required"), map=dir.resolve("units");
        try {
            String first="unit 0x20 0x24 0 0x20 0\n";
            // Preliminary end may be zero. Header and optional starts are allowed.
            String valid="# table\n"+first+"unit 0x24 0 1 0x20 0\nunit 0x30 0x40 0 0x30 1\n";
            Files.writeString(entries,"0x20\n0x30\n");
            Files.writeString(map,valid);
            AotEntryCoverage.requireUnits(entries,map,3);
            for(String invalid:List.of("",first,first+valid,valid+first,
                    valid.replace("0x24 0 ","0x24 bad "),valid.replace("0x30","0x20000000"),
                    valid.replace("0x30 1","0x30"),valid.replace("1 0x20","2 0x20"),
                    valid.replace("0x30 1","0x30 1 0"),valid.replace("0x30 1","0xZZ 1"))){
                Files.writeString(map,invalid);
                try {
                    AotEntryCoverage.requireUnits(entries,map);
                    throw new AssertionError(invalid);
                } catch(IOException expected) { /* rejected */ }
            }
            System.out.println("PASS ARM64 map coverage and malformed rows");
        } finally {
            Files.deleteIfExists(entries);
            Files.deleteIfExists(map);
            Files.delete(dir);
        }
    }
}
