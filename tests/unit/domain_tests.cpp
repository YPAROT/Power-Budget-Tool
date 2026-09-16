#include <QtTest>
#include "domain/calculator.h"
using namespace pbt::domain;
class DomainTests : public QObject {
    Q_OBJECT
private slots:
    void directLoad();
    void linearPositive();
    void linearNegative();
    void linearRejectsPolarity();
    void parallelLoads();
    void scenarioEnergy();
    void profileWarning();
    void containerAggregates();
};
static Project chain(Component converter,VoltageV sourceVoltage,PowerW loadPower){Project p;p.name="test";auto source=makeSource("source",sourceVoltage);auto load=makeLoad("load",loadPower);auto n1=makeNet("input"),n2=makeNet("output");auto sid=source.id,cid=converter.id,lid=load.id;auto so=*source.output,ci=*converter.input,co=*converter.output,li=*load.input;p.schematic.addComponent(source);p.schematic.addComponent(converter);p.schematic.addComponent(load);p.schematic.addNet(n1);p.schematic.addNet(n2);p.schematic.connectProducer(n1.id,so);p.schematic.connectConsumer(n1.id,ci);p.schematic.connectProducer(n2.id,co);p.schematic.connectConsumer(n2.id,li);return p;}
void DomainTests::directLoad(){Project p;auto s=makeSource("S",{28}),l=makeLoad("L",{10});auto n=makeNet("28V");auto sid=s.id;auto lid=l.id;auto so=*s.output;auto li=*l.input;p.schematic.addComponent(s);p.schematic.addComponent(l);p.schematic.addNet(n);p.schematic.connectProducer(n.id,so);p.schematic.connectConsumer(n.id,li);auto r=Calculator{}.calculate(p);QCOMPARE(r.status,AnalysisStatus::Valid);QCOMPARE(r.totalSourcePower.value,10.0);QCOMPARE(r.components[lid].input.value,10.0);QCOMPARE(r.components[sid].current.value,10.0/28.0);}
void DomainTests::linearPositive(){auto c=makeLinearConverter("LDO",{5});auto id=c.id;auto p=chain(c,{12},{10});auto r=Calculator{}.calculate(p);QCOMPARE(r.components[id].input.value,24.0);QCOMPARE(r.components[id].loss.value,14.0);}
void DomainTests::linearNegative(){auto c=makeLinearConverter("LDO-",{-5});auto id=c.id;auto p=chain(c,{-12},{10});auto r=Calculator{}.calculate(p);QCOMPARE(r.components[id].input.value,24.0);QCOMPARE(r.components[id].loss.value,14.0);}
void DomainTests::linearRejectsPolarity(){auto c=makeLinearConverter("bad",{-5});auto p=chain(c,{12},{10});auto r=Calculator{}.calculate(p);QCOMPARE(r.status,AnalysisStatus::Incomplete);}
void DomainTests::parallelLoads(){Project p;auto s=makeSource("S",{10}),a=makeLoad("A",{3}),b=makeLoad("B",{7});auto n=makeNet("rail");auto so=*s.output,ai=*a.input,bi=*b.input;p.schematic.addComponent(s);p.schematic.addComponent(a);p.schematic.addComponent(b);p.schematic.addNet(n);p.schematic.connectProducer(n.id,so);p.schematic.connectConsumer(n.id,ai);p.schematic.connectConsumer(n.id,bi);QCOMPARE(Calculator{}.calculate(p).totalSourcePower.value,10.0);}
void DomainTests::scenarioEnergy(){Project p;auto s=makeSource("S",{5}),l=makeLoad("L",{2});auto n=makeNet("r");auto so=*s.output,li=*l.input;p.schematic.addComponent(s);p.schematic.addComponent(l);p.schematic.addNet(n);p.schematic.connectProducer(n.id,so);p.schematic.connectConsumer(n.id,li);OperatingMode m{newId<ModeTag>(),"veille",{{s.id,true},{l.id,true}}};p.modes[m.id]=m;OperationalScenario sc{newId<ScenarioTag>(),"mission",1.2,{{m.id,{30}}}};p.scenarios[sc.id]=sc;auto r=Calculator{}.calculateScenarios(p);QCOMPARE(r[0].nominalEnergyJ,60.0);QCOMPARE(r[0].marginEnergyJ,72.0);}
void DomainTests::profileWarning(){Project p;auto s=makeSource("S",{5}),l=makeLoad("L",{10});auto n=makeNet("r");auto so=*s.output,li=*l.input;p.schematic.addComponent(s);p.schematic.addComponent(l);p.schematic.addNet(n);p.schematic.connectProducer(n.id,so);p.schematic.connectConsumer(n.id,li);AnalysisProfile f;f.id=newId<ProfileTag>();f.sourcePowerMax[s.id]={5};p.profiles[f.id]=f;QCOMPARE(Calculator{}.calculate(p,{},f.id).status,AnalysisStatus::Warning);}
void DomainTests::containerAggregates(){auto cv=makeLinearConverter("LDO",{5});auto cvId=cv.id;auto p=chain(cv,{12},{10});ComponentId loadId;for(auto&[id,c]:p.schematic.components())if(std::holds_alternative<ConstantPowerLoadSpec>(c.spec))loadId=id;Container box{newId<ContainerTag>(),"Payload",{}, {cvId,loadId}};auto boxId=box.id;QVERIFY(p.schematic.addContainer(box).accepted);auto r=Calculator{}.calculate(p);QCOMPARE(r.containers[boxId].input.value,24.0);QCOMPARE(r.containers[boxId].output.value,0.0);QCOMPARE(r.containers[boxId].loss.value,24.0);}
QTEST_APPLESS_MAIN(DomainTests)
#include "domain_tests.moc"
