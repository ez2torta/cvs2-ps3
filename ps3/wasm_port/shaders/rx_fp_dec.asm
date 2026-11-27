!!FP2.0
TEX R0, fragment.texcoord[0], texture[0], 2D;
MOV R3, fragment.texcoord[2];
ADD R1, R0, R3;
MOV result.color, R1;
END
