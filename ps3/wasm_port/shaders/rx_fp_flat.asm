!!FP2.0
MOV R2, fragment.texcoord[1];
MOV R3, fragment.texcoord[2];
ADD R1, R2, R3;
MOV result.color, R1;
END
