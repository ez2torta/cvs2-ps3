!!FP2.0
TEX R0, fragment.texcoord[0], texture[0], 2D;
MOV R2, fragment.texcoord[1];
MOV R3, fragment.texcoord[2];
ADD R4, R0, -R2;
MAD R1, R0.wwww, R4, R2;
ADD R1.xyz, R1, R3;
MOV R1.w, R2.w;
MOV result.color, R1;
END
