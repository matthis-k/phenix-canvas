//! Options and behavior that a plugin adds to the tools of other plugins.
//! A tool declares only what it can do by itself. Extensions append their own
//! parameters to it and transform its input accordingly.
use super::*;

/// What an extension may add to. A tool names its kind, never a plugin.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub enum ExtensionTarget{
    /// `drafting` marks an instrument for precise lines, whose aids may start on.
    Brush{drafting:bool},
    Eraser,
}
/// A stroke in document space before the brush draws it.
pub struct StrokeInput{
    pub samples:Vec<PointerSample>,
    pub details:Presentation,
    pub format:MeasurementFormat,
    /// The samples already follow an exact path, so the brush must not smooth them.
    pub exact:bool,
    /// The gesture leaves no mark.
    pub empty:bool,
}
/// What an eraser may touch. By itself it erases drawings as a whole.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct EraseRules{
    pub scope:SelectionScope,
    /// Erase only the touched edges of a shape.
    pub parts:bool,
    pub selected_only:bool,
}
impl Default for EraseRules{
    fn default()->Self{Self{scope:SelectionScope::Artwork,parts:false,selected_only:false}}
}
pub trait ToolExtension:Send+Sync{
    fn id(&self)->&'static str;
    /// Extensions run from low to high, each on the result of the one before.
    /// Equal values run in the order of their IDs.
    fn order(&self)->i32{0}
    /// The extension is offered while any offered tool satisfies this. Options
    /// must not appear without the tools that give them a purpose.
    fn offered_with(&self,tool:&dyn Tool)->bool;
    fn parameters(&self,target:ExtensionTarget,profile:InteractionProfile)->Vec<Parameter>;
    fn stroke(&self,_ctx:&ToolRead<'_>,_settings:&Value,_stroke:&mut StrokeInput)->Result<()>{Ok(())}
    fn erase(&self,_ctx:&ToolRead<'_>,_settings:&Value,_rules:&mut EraseRules){}
    fn overlay(&self,_target:ExtensionTarget,_ctx:&ToolRead<'_>,_settings:&Value,_out:&mut Vec<Primitive>)->Result<()>{Ok(())}
}
pub struct ToolExtensionContribution(pub Box<dyn ToolExtension>);
impl Contribution for ToolExtensionContribution{
    const KIND:&'static str="canvas.tool-extension";
    fn id(&self)->&str{self.0.id()}
}
impl<'a> ToolRead<'a>{
    pub fn extensions(&self)->impl Iterator<Item=&'a dyn ToolExtension>+use<'a>{self.contributions.extensions()}
    /// The tool's own parameters, followed by those of the offered extensions.
    /// A tool's own key always wins.
    pub fn extended_parameters(&self,target:ExtensionTarget,mut own:Vec<Parameter>)->Vec<Parameter>{
        for extension in self.extensions(){
            for parameter in extension.parameters(target,self.profile){
                if own.iter().all(|p|p.key!=parameter.key){own.push(parameter);}
            }
        }
        own
    }
}
