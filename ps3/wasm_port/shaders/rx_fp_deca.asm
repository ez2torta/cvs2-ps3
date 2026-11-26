!!FP2.0
TEX R0, fragment.texcoord[0], texture[0], 2D;
LRP R1, R0.wwww, R0, fragment.texcoord[1];
ADD R1.xyz, R1, fragment.texcoord[2];
MOV R1.w, fragment.texcoord[1].w;
LRP R1.xyz, fragment.texcoord[3].wwww, fragment.texcoord[3], R1;
MOV result.color, R1;
END
