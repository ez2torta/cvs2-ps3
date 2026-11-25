!!FP2.0
TEX R0, fragment.texcoord[0], texture[0], 2D;
MOV R1, R0;
MOV R1.w, fragment.texcoord[1].w;
MOV result.color, R1;
END
