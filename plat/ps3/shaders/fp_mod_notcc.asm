!!FP2.0
TEX R0, fragment.texcoord[0], texture[0], 2D;
MUL R1, R0, fragment.texcoord[1];
MOV R1.w, fragment.texcoord[1].w;
MOV result.color, R1;
END
