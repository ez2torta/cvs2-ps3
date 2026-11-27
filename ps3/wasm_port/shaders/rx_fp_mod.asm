!!FP2.0
TEX R0, fragment.texcoord[0], texture[0], 2D;
MOV R2, fragment.texcoord[1];
MOV R3, fragment.texcoord[2];
MAD R1, R0, R2, R3;
MOV R1.w, R0.w;
MOV result.color, R1;
END
