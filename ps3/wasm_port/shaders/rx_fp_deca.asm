!!FP2.0
TEX R0, fragment.texcoord[0], texture[0], 2D;
ADD R2, R0, -fragment.texcoord[1];
MAD R1, R0.wwww, R2, fragment.texcoord[1];
ADD R1.xyz, R1, fragment.texcoord[2];
MOV R1.w, fragment.texcoord[1].w;
MOV result.color, R1;
END
