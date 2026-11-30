#version 440
layout(location=0) in vec2 paper;
layout(location=1) in vec2 vContact;
layout(location=2) flat in float vLength;
layout(location=3) flat in vec4 vTransfer;
layout(location=4) flat in vec4 vGrain;
layout(location=5) flat in vec4 vMaterial;
layout(location=0) out vec4 fragColor;
layout(std140,binding=0) uniform buf { mat4 qt_Matrix; float qt_Opacity; } ubuf;
layout(binding=1) uniform sampler2D paperField;
void main(){
    float dose=0.0; float edge=0.0;
    if(vGrain.w>0.5){
        edge=length(vContact);
        dose=smoothstep(0.0,0.25,max(0.0,1.0-edge*edge));
    }else if(vLength>0.000001){
        float along=vContact.x;
        edge=abs(vContact.y);
        float radius=sqrt(max(0.0,1.0-edge*edge));
        // Exact finite sweep integral: adjacent segments do not each stamp a
        // full end-cap. Optical mass is proportional to traversed distance.
        // Normalize the chord length over the flat contact interior.
        // The last ~13% of the radius still rolls off to zero. The
        // correction depends only on cross-section, so finite sweep
        // contributions remain additive along a straight contact.
        dose=0.5*max(0.0,min(vLength,along+radius)-max(0.0,along-radius))
            /max(radius,0.5);
    }
    vec2 cell=paper/max(vGrain.x,0.0001);
    // Derivatives must be evaluated before non-uniform discard.
    vec2 cellDx=dFdx(cell),cellDy=dFdy(cell);
    vec2 footprint=abs(cellDx)+abs(cellDy);
    float lod=smoothstep(0.35,1.5,max(footprint.x,footprint.y));
    if(dose<=0.0){discard;}
    // Subpixel grain takes the inexpensive average path. This is critical
    // on tablets at ordinary zoom: no hash evaluation per tiny grain.
    float meanCoverage=clamp(vTransfer.x*(1.0-0.5*vTransfer.y),0.0,1.0);
    float pigment=meanCoverage*(1.0-0.5*vGrain.y);
    if(lod<0.999){
        // Two continuous scales make irregular paper valleys, rather than
        // regularly spaced cells. The small scale shares the paper seed,
        // independent of where an individual stroke started.
        // One filtered read of the shared composite paper height field.
        // Explicit gradients are required after the nonuniform discard.
        float relief=textureGrad(paperField,cell/256.0,cellDx/256.0,cellDy/256.0).r;
        float threshold=1.0-meanCoverage;
        float spread=0.16+0.12*lod;
        float recruited=smoothstep(threshold-spread,threshold+spread,relief);
        float rough=1.0-vGrain.y*(1.0-relief);
        // Allow deposition in valleys instead of permanently excluding
        // them. Strongly recruited contacts have a higher minimum dose.
        float coverageSquared=meanCoverage*meanCoverage;
        float floorDose=0.025+0.35*coverageSquared*coverageSquared;
        pigment=mix(mix(floorDose,1.0,recruited)*rough,pigment,lod);
    }
    // Edge attenuation is confined to the contact boundary, not
    // the whole cross-section. Grain modulates pigment, not geometry.
    float rim=smoothstep(0.85,1.0,edge);
    float mass=vTransfer.z*max(0.0,1.0-vTransfer.w*rim)*pigment;
    float alpha=(1.0-exp(-dose*mass*vMaterial.a))*ubuf.qt_Opacity;
    fragColor=vec4(vMaterial.rgb*alpha,alpha);
}
