use canvas_demo::walkthrough::{catalog,execute,page,scenarios};
#[test]
fn light_walkthroughs_and_tutorials_share_the_same_deterministic_run(){
    let scenarios=scenarios();
    let _=catalog(&canvas_standard::contributions().unwrap(),&scenarios);
    for scenario in scenarios{
        eprintln!("scenario: {}",scenario.id);
        let a=execute(&scenario).unwrap();
        let b=execute(&scenario).unwrap();
        assert_eq!(a.document,b.document,"{} final document",scenario.id);
        assert_eq!(a.steps,b.steps,"{} observed steps",scenario.id);
        assert_eq!(a.frames,b.frames,"{} captured frames",scenario.id);
        assert_eq!(page(&a),page(&b),"{} tutorial",scenario.id);
        assert!(!a.frames.is_empty());
    }
}
