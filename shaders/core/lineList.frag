#version 450
layout( location = 0 ) in vec4 inColor;
layout( location = 1 ) flat in uint inPickId;
layout( location = 0 ) out vec4 outFragColor;
layout( location = 1 ) out uint outPickId;
void main() {
	outFragColor = inColor;
	outPickId    = inPickId;
}
